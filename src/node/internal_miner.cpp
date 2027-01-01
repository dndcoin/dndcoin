// Copyright (c) 2026-present The DNDcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <node/internal_miner.h>

#include <chain.h>
#include <common/system.h>
#include <consensus/merkle.h>
#include <interfaces/mining.h>
#include <net.h>
#include <node/context.h>
#include <node/miner.h>
#include <node/mining_types.h>
#include <pow.h>
#include <random.h>
#include <tinyformat.h>
#include <util/batchpriority.h>
#include <util/check.h>
#include <util/log.h>
#include <util/threadnames.h>
#include <validation.h>

#include <algorithm>
#include <exception>
#include <limits>

using namespace std::chrono_literals;

namespace node {
//! How long a block template is used before new transactions and the time are picked up.
static constexpr auto TEMPLATE_LIFETIME{30s};
//! After the first connection, time given to peers to tell about a longer chain.
static constexpr auto PEER_GRACE_PERIOD{60s};
//! A header without its block must not stop mining for longer than this.
static constexpr auto MAX_WAIT_FOR_BLOCKS{120s};
//! The hash rate is averaged over this period.
static constexpr auto HASHRATE_WINDOW{30s};

int DefaultMinerThreads()
{
    return std::clamp(GetNumCores() / 2, 1, MAX_DEFAULT_MINER_THREADS);
}

InternalMiner::InternalMiner(NodeContext& node) : m_node{node} {}

InternalMiner::~InternalMiner() { Stop(); }

void InternalMiner::Start(const CScript& script, int threads, bool force)
{
    LOCK(m_control_mutex);
    StopThreads();

    threads = std::clamp(threads, 1, MAX_MINER_THREADS);
    m_stop = false;
    m_hashes = 0;
    m_blocks_found = 0;
    m_connected_since = {};
    m_tip_changed = Clock::now();
    m_last_tip.SetNull();
    {
        LOCK(m_mutex);
        m_started = Clock::now();
        m_samples.clear();
        m_status = {};
        m_status.running = true;
        m_status.state = "starting";
        m_status.threads = threads;
        m_status.script = script;
    }
    LogInfo("Miner: starting %d threads", threads);
    m_threads.emplace_back(&InternalMiner::Coordinate, this, script, force);
    for (int i{0}; i < threads; ++i) {
        m_threads.emplace_back(&InternalMiner::Work, this, i, threads);
    }
}

void InternalMiner::Stop()
{
    LOCK(m_control_mutex);
    StopThreads();
}

void InternalMiner::StopThreads()
{
    if (m_threads.empty()) return;
    Interrupt();
    for (auto& thread : m_threads) thread.join();
    m_threads.clear();
    LOCK(m_mutex);
    m_job.reset();
    m_samples.clear();
    m_status = {};
    LogInfo("Miner: stopped, %d blocks found", m_blocks_found.load());
}

void InternalMiner::Interrupt()
{
    {
        // Under the mutex, so that a thread about to wait cannot miss the notification.
        LOCK(m_mutex);
        m_stop = true;
        m_current_job = 0;
    }
    m_cv.notify_all();
}

InternalMinerStatus InternalMiner::GetStatus()
{
    LOCK(m_mutex);
    InternalMinerStatus status{m_status};
    status.blocks_found = m_blocks_found;
    if (status.running) status.uptime = std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - m_started);
    if (m_samples.size() >= 2) {
        const auto& [first_time, first_hashes]{m_samples.front()};
        const auto& [last_time, last_hashes]{m_samples.back()};
        const double seconds{std::chrono::duration<double>(last_time - first_time).count()};
        if (seconds > 0) status.hashrate = (last_hashes - first_hashes) / seconds;
    }
    return status;
}

void InternalMiner::SampleHashrate()
{
    const auto now{Clock::now()};
    LOCK(m_mutex);
    if (!m_samples.empty() && now - m_samples.back().first < 1s) return;
    m_samples.emplace_back(now, m_hashes);
    while (m_samples.size() > 2 && now - m_samples.front().first > HASHRATE_WINDOW) m_samples.pop_front();
}

void InternalMiner::Pause(std::chrono::milliseconds time)
{
    SampleHashrate();
    WAIT_LOCK(m_mutex, lock);
    if (!m_stop) m_cv.wait_for(lock, time);
}

InternalMiner::State InternalMiner::CheckReady()
{
    const auto now{Clock::now()};
    if (!m_node.connman || m_node.connman->GetNodeCount(ConnectionDirection::Both) == 0) {
        m_connected_since = {};
        return State::WAITING_FOR_PEERS;
    }
    if (m_connected_since == Clock::time_point{}) m_connected_since = now;

    ChainstateManager& chainman{*Assert(m_node.chainman)};
    LOCK(cs_main);
    const CBlockIndex* tip{chainman.ActiveChain().Tip()};
    if (!tip) return State::SYNCING;
    if (tip->GetBlockHash() != m_last_tip) {
        m_last_tip = tip->GetBlockHash();
        m_tip_changed = now;
    }
    const CBlockIndex* best_header{chainman.m_best_header};
    if (best_header && best_header->nChainWork > tip->nChainWork && now - m_tip_changed < MAX_WAIT_FOR_BLOCKS) {
        return State::SYNCING;
    }
    // On a new network, or one that stood still for a day, the node counts as "in initial
    // download" until somebody mines, so that alone must not stop the miner for good.
    if (chainman.IsInitialBlockDownload() && now - m_connected_since < PEER_GRACE_PERIOD) {
        return State::SYNCING;
    }
    return State::MINING;
}

void InternalMiner::Coordinate(CScript script, bool force)
{
    util::ThreadRename("miner");
    ChainstateManager& chainman{*Assert(m_node.chainman)};
    interfaces::Mining& mining{*Assert(m_node.mining)};
    FastRandomContext rng;
    uint64_t last_id{0};

    const auto set_state{[&](State state) EXCLUSIVE_LOCKS_REQUIRED(!m_mutex) {
        LOCK(m_mutex);
        switch (state) {
        case State::WAITING_FOR_PEERS: m_status.state = "waiting for peers"; break;
        case State::SYNCING: m_status.state = "syncing"; break;
        case State::MINING: m_status.state = "mining"; break;
        case State::FAILED: m_status.state = "cannot create a block, see debug.log"; break;
        }
        if (state != State::MINING) {
            m_job.reset();
            m_current_job = 0;
        }
    }};

    while (!m_stop) {
        if (const State state{force ? State::MINING : CheckReady()}; state != State::MINING) {
            set_state(state);
            Pause(1s);
            continue;
        }

        auto job{std::make_shared<Job>()};
        try {
            const auto block_template{mining.createNewBlock({.coinbase_output_script = script}, /*cooldown=*/false)};
            if (!block_template) { // the node is shutting down
                Pause(1s);
                continue;
            }
            job->block = block_template->getBlock();
        } catch (const std::exception& e) {
            LogWarning("Miner: cannot create a block template: %s", e.what());
            set_state(State::FAILED);
            Pause(5s);
            continue;
        }
        job->block.hashMerkleRoot = BlockMerkleRoot(job->block);
        job->id = ++last_id;
        job->first_nonce = rng.rand32();
        const uint256 prev_block{job->block.hashPrevBlock};
        set_state(State::MINING);
        {
            LOCK(m_mutex);
            if (m_stop) return;
            m_job = std::move(job);
            m_current_job = last_id;
        }
        m_cv.notify_all();

        const auto expires{Clock::now() + TEMPLATE_LIFETIME};
        while (!m_stop && m_current_job == last_id && Clock::now() < expires) {
            Pause(200ms);
            if (WITH_LOCK(cs_main, return chainman.ActiveChain().Tip()->GetBlockHash()) != prev_block) break;
            if (!force && CheckReady() != State::MINING) break;
        }
    }
}

void InternalMiner::Work(int index, int threads)
{
    util::ThreadRename(strprintf("miner.%d", index));
    ScheduleIdlePriority();
    const Consensus::Params& consensus{Assert(m_node.chainman)->GetConsensus()};
    PoWScratch scratch;
    uint64_t last_id{0};

    while (true) {
        std::shared_ptr<const Job> job;
        {
            WAIT_LOCK(m_mutex, lock);
            m_cv.wait(lock, [&]() EXCLUSIVE_LOCKS_REQUIRED(m_mutex) { return m_stop || (m_job && m_job->id != last_id); });
            if (m_stop) return;
            job = m_job;
        }
        last_id = job->id;

        // At a few hundred hashes per second, a thread never leaves its part of the nonce range.
        CBlockHeader header{static_cast<const CBlockHeader&>(job->block)};
        header.nNonce = job->first_nonce + static_cast<uint32_t>(index) * (std::numeric_limits<uint32_t>::max() / threads);
        while (m_current_job == job->id) {
            const uint256 hash{header.GetPoWHash(scratch)};
            ++m_hashes;
            if (CheckProofOfWork(hash, header.nBits, consensus)) {
                // Only the first solution counts; the others stop working on this block.
                uint64_t expected{job->id};
                if (m_current_job.compare_exchange_strong(expected, 0)) Submit(*job, header.nNonce);
                break;
            }
            ++header.nNonce;
        }
    }
}

void InternalMiner::Submit(const Job& job, uint32_t nonce)
{
    auto block{std::make_shared<CBlock>(job.block)};
    block->nNonce = nonce;
    std::string reason, debug;
    if (SubmitBlock(*Assert(m_node.chainman), block, reason, debug)) {
        ++m_blocks_found;
        LogInfo("Miner: found block %s", block->GetHash().ToString());
    } else {
        LogWarning("Miner: block %s was not accepted: %s %s", block->GetHash().ToString(), reason, debug);
    }
    m_cv.notify_all(); // the coordinator prepares the next block at once
}
} // namespace node
