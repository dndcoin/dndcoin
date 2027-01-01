// Copyright (c) 2026-present The DNDcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#ifndef BITCOIN_NODE_INTERNAL_MINER_H
#define BITCOIN_NODE_INTERNAL_MINER_H

#include <primitives/block.h>
#include <script/script.h>
#include <sync.h>
#include <threadsafety.h>
#include <uint256.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace node {
struct NodeContext;

//! Upper bound for the number of mining threads (each one uses 8 MiB of memory).
static constexpr int MAX_MINER_THREADS{256};
//! yespower is limited by memory speed: more threads than this rarely help on a home computer.
static constexpr int MAX_DEFAULT_MINER_THREADS{8};

//! Half of the processor threads, between 1 and MAX_DEFAULT_MINER_THREADS.
int DefaultMinerThreads();

struct InternalMinerStatus {
    bool running{false};
    std::string state{"stopped"};
    int threads{0};
    double hashrate{0};
    uint64_t blocks_found{0};
    CScript script;
    std::chrono::seconds uptime{0};
};

/**
 * Mines blocks with the processor of this computer, inside the node.
 *
 * One coordinator thread keeps a fresh block template; worker threads hash it, each in its own
 * part of the nonce range. Blocks go through the same validation as blocks from the network.
 *
 * Unless started with force, mining waits until the node has a connection and has caught up with
 * its peers: blocks mined before that would be on a branch that nobody else follows.
 */
class InternalMiner
{
public:
    explicit InternalMiner(NodeContext& node);
    ~InternalMiner();

    //! Start mining to script. If the miner is running already, restart it with these settings.
    void Start(const CScript& script, int threads, bool force) EXCLUSIVE_LOCKS_REQUIRED(!m_control_mutex, !m_mutex);
    //! Stop mining and wait for the threads to finish. Does nothing if the miner is not running.
    void Stop() EXCLUSIVE_LOCKS_REQUIRED(!m_control_mutex, !m_mutex);
    //! Ask the threads to finish, without waiting for them.
    void Interrupt() EXCLUSIVE_LOCKS_REQUIRED(!m_mutex);
    InternalMinerStatus GetStatus() EXCLUSIVE_LOCKS_REQUIRED(!m_mutex);

private:
    enum class State { WAITING_FOR_PEERS, SYNCING, MINING, FAILED };

    struct Job {
        uint64_t id;
        CBlock block;
        uint32_t first_nonce;
    };

    using Clock = std::chrono::steady_clock;

    void StopThreads() EXCLUSIVE_LOCKS_REQUIRED(m_control_mutex, !m_mutex);
    void Coordinate(CScript script, bool force) EXCLUSIVE_LOCKS_REQUIRED(!m_mutex);
    void Work(int index, int threads) EXCLUSIVE_LOCKS_REQUIRED(!m_mutex);
    void Submit(const Job& job, uint32_t nonce);
    //! Whether it makes sense to mine now. Called by the coordinator thread only.
    State CheckReady();
    void SampleHashrate() EXCLUSIVE_LOCKS_REQUIRED(!m_mutex);
    void Pause(std::chrono::milliseconds time) EXCLUSIVE_LOCKS_REQUIRED(!m_mutex);

    NodeContext& m_node;

    //! Held while threads are started or joined.
    Mutex m_control_mutex;
    std::vector<std::thread> m_threads GUARDED_BY(m_control_mutex);

    Mutex m_mutex;
    std::condition_variable m_cv;
    std::shared_ptr<const Job> m_job GUARDED_BY(m_mutex);
    std::deque<std::pair<Clock::time_point, uint64_t>> m_samples GUARDED_BY(m_mutex);
    InternalMinerStatus m_status GUARDED_BY(m_mutex);
    Clock::time_point m_started GUARDED_BY(m_mutex);

    std::atomic<bool> m_stop{false};
    //! Id of the job worth working on, or 0: workers drop any other job after the current hash.
    std::atomic<uint64_t> m_current_job{0};
    std::atomic<uint64_t> m_hashes{0};
    std::atomic<uint64_t> m_blocks_found{0};

    // Used by the coordinator thread only.
    Clock::time_point m_connected_since{};
    Clock::time_point m_tip_changed{};
    uint256 m_last_tip;
};
} // namespace node

#endif // BITCOIN_NODE_INTERNAL_MINER_H
