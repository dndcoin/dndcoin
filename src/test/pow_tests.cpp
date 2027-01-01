// Copyright (c) 2015-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <chain.h>
#include <chainparams.h>
#include <pow.h>
#include <test/util/random.h>
#include <test/util/common.h>
#include <test/util/setup_common.h>
#include <util/chaintype.h>

#include <boost/test/unit_test.hpp>

#include <algorithm>
#include <cmath>
#include <deque>
#include <utility>
#include <vector>

BOOST_FIXTURE_TEST_SUITE(pow_tests, BasicTestingSetup)

/** DNDcoin: a synthetic header chain for testing the per-block (LWMA-1) retarget. */
struct LwmaChain {
    const Consensus::Params params;
    std::deque<CBlockIndex> blocks;

    explicit LwmaChain(const Consensus::Params& p) : params{p}
    {
        CBlockIndex& genesis = blocks.emplace_back();
        genesis.nHeight = 0;
        genesis.nTime = 1798329600;
        genesis.nBits = UintToArith256(params.powLimit).GetCompact();
    }
    void Add(int64_t solvetime, unsigned int bits)
    {
        CBlockIndex* prev = &blocks.back();
        CBlockIndex& block = blocks.emplace_back();
        block.pprev = prev;
        block.nHeight = prev->nHeight + 1;
        block.nTime = prev->nTime + solvetime;
        block.nBits = bits;
    }
    unsigned int Next() const
    {
        CBlockHeader header;
        return GetNextWorkRequired(&blocks.back(), &header, params);
    }
    double NextTarget() const { return arith_uint256().SetCompact(Next()).getdouble(); }
    double Limit() const { return UintToArith256(params.powLimit).getdouble(); }
};

/* The first N blocks are mined at the minimum difficulty, whatever their timestamps. */
BOOST_AUTO_TEST_CASE(lwma_first_blocks_at_pow_limit)
{
    LwmaChain chain{CreateChainParams(*m_node.args, ChainType::MAIN)->GetConsensus()};
    const unsigned int limit{UintToArith256(chain.params.powLimit).GetCompact()};
    for (int i = 0; i < chain.params.nLwmaAveragingWindow; ++i) {
        BOOST_CHECK_EQUAL(chain.Next(), limit);
        chain.Add(/*solvetime=*/1, limit);
    }
    // One block later the fast blocks must raise the difficulty.
    BOOST_CHECK(chain.NextTarget() < chain.Limit() / 100);
}

/* Blocks exactly on schedule keep the difficulty; faster or slower ones move it proportionally. */
BOOST_AUTO_TEST_CASE(lwma_is_proportional_to_solvetime)
{
    const auto params{CreateChainParams(*m_node.args, ChainType::MAIN)->GetConsensus()};
    const unsigned int bits{0x1e00ffff}; // 256 times harder than the limit
    const double target{arith_uint256().SetCompact(bits).getdouble()};
    for (const auto& [solvetime, ratio] : std::vector<std::pair<int64_t, double>>{{600, 1.0}, {300, 0.5}, {60, 0.1}, {1200, 2.0}, {3600, 6.0}, {360000, 6.0}}) {
        LwmaChain chain{params};
        for (int i = 0; i < 100; ++i) chain.Add(solvetime, bits);
        BOOST_CHECK_CLOSE(chain.NextTarget() / target, ratio, /*percent=*/0.1);
    }
    // The result never gets easier than the limit.
    LwmaChain easy{params};
    for (int i = 0; i < 100; ++i) easy.Add(3600, UintToArith256(params.powLimit).GetCompact());
    BOOST_CHECK_EQUAL(easy.Next(), UintToArith256(params.powLimit).GetCompact());
}

/* Out-of-order timestamps never produce a zero, negative or easier-than-limit target. */
BOOST_AUTO_TEST_CASE(lwma_out_of_order_timestamps)
{
    LwmaChain chain{CreateChainParams(*m_node.args, ChainType::MAIN)->GetConsensus()};
    for (int i = 0; i < 200; ++i) chain.Add(i % 2 ? 1800 : -600, 0x1e00ffff); // 600 seconds on average
    BOOST_CHECK(chain.NextTarget() > 0);
    BOOST_CHECK(chain.NextTarget() < chain.Limit());
    LwmaChain frozen{chain.params};
    for (int i = 0; i < 200; ++i) frozen.Add(0, 0x1e00ffff);
    BOOST_CHECK(frozen.NextTarget() > 0);
}

/* Miners join and leave: the block time must come back to ~10 minutes, and no wait may be extreme. */
BOOST_AUTO_TEST_CASE(lwma_simulated_network)
{
    LwmaChain chain{CreateChainParams(*m_node.args, ChainType::MAIN)->GetConsensus()};
    const double two256{std::pow(2.0, 256)};
    // Mines `count` blocks with the given hash rate, returns the average block time of the last `tail` ones.
    const auto mine{[&](double hashrate, int count, int tail) {
        int64_t total{0};
        for (int i = 0; i < count; ++i) {
            const double expected{two256 / chain.NextTarget() / hashrate};
            const double u{(m_rng.randrange(1'000'000) + 1) / 1'000'001.0};
            const int64_t solvetime{std::max<int64_t>(1, std::llround(-std::log(u) * expected))};
            chain.Add(solvetime, chain.Next());
            if (i >= count - tail) total += solvetime;
        }
        return double(total) / tail;
    }};
    const double one_pc{mine(3'000, 3000, 2500)};
    BOOST_CHECK_MESSAGE(one_pc > 500 && one_pc < 700, "one PC: " << one_pc);
    const double ten_times_more{mine(30'000, 3000, 2500)};
    BOOST_CHECK_MESSAGE(ten_times_more > 500 && ten_times_more < 700, "x10 miners: " << ten_times_more);
    // 90% of the hash rate disappears at once: within 150 blocks the network is back on schedule.
    const double after_leaving{mine(3'000, 3150, 3000)};
    BOOST_CHECK_MESSAGE(after_leaving > 500 && after_leaving < 700, "after 90% left: " << after_leaving);
}

/* Headers sync must allow the difficulty to change at every block. */
BOOST_AUTO_TEST_CASE(lwma_permitted_transitions)
{
    const auto params{CreateChainParams(*m_node.args, ChainType::MAIN)->GetConsensus()};
    BOOST_CHECK(PermittedDifficultyTransition(params, 100, 0x1e00ffff, 0x1d00ffff));
    BOOST_CHECK(PermittedDifficultyTransition(params, 101, 0x1d00ffff, 0x1e00ffff));
}

BOOST_AUTO_TEST_CASE(CheckProofOfWork_test_negative_target)
{
    const auto consensus = CreateChainParams(*m_node.args, ChainType::MAIN)->GetConsensus();
    uint256 hash;
    unsigned int nBits;
    nBits = UintToArith256(consensus.powLimit).GetCompact(true);
    hash = uint256{1};
    BOOST_CHECK(!CheckProofOfWork(hash, nBits, consensus));
}

BOOST_AUTO_TEST_CASE(CheckProofOfWork_test_overflow_target)
{
    const auto consensus = CreateChainParams(*m_node.args, ChainType::MAIN)->GetConsensus();
    uint256 hash;
    unsigned int nBits{~0x00800000U};
    hash = uint256{1};
    BOOST_CHECK(!CheckProofOfWork(hash, nBits, consensus));
}

BOOST_AUTO_TEST_CASE(CheckProofOfWork_test_too_easy_target)
{
    const auto consensus = CreateChainParams(*m_node.args, ChainType::MAIN)->GetConsensus();
    uint256 hash;
    unsigned int nBits;
    arith_uint256 nBits_arith = UintToArith256(consensus.powLimit);
    nBits_arith *= 2;
    nBits = nBits_arith.GetCompact();
    hash = uint256{1};
    BOOST_CHECK(!CheckProofOfWork(hash, nBits, consensus));
}

BOOST_AUTO_TEST_CASE(CheckProofOfWork_test_biger_hash_than_target)
{
    const auto consensus = CreateChainParams(*m_node.args, ChainType::MAIN)->GetConsensus();
    uint256 hash;
    unsigned int nBits;
    arith_uint256 hash_arith = UintToArith256(consensus.powLimit);
    nBits = hash_arith.GetCompact();
    hash_arith *= 2; // hash > nBits
    hash = ArithToUint256(hash_arith);
    BOOST_CHECK(!CheckProofOfWork(hash, nBits, consensus));
}

BOOST_AUTO_TEST_CASE(CheckProofOfWork_test_zero_target)
{
    const auto consensus = CreateChainParams(*m_node.args, ChainType::MAIN)->GetConsensus();
    uint256 hash;
    unsigned int nBits;
    arith_uint256 hash_arith{0};
    nBits = hash_arith.GetCompact();
    hash = ArithToUint256(hash_arith);
    BOOST_CHECK(!CheckProofOfWork(hash, nBits, consensus));
}

BOOST_AUTO_TEST_CASE(GetBlockProofEquivalentTime_test)
{
    const auto chainParams = CreateChainParams(*m_node.args, ChainType::MAIN);
    std::vector<CBlockIndex> blocks(10000);
    for (int i = 0; i < 10000; i++) {
        blocks[i].pprev = i ? &blocks[i - 1] : nullptr;
        blocks[i].nHeight = i;
        blocks[i].nTime = 1269211443 + i * chainParams->GetConsensus().nPowTargetSpacing;
        blocks[i].nBits = 0x207fffff; /* target 0x7fffff000... */
        blocks[i].nChainWork = i ? blocks[i - 1].nChainWork + GetBlockProof(blocks[i - 1]) : arith_uint256(0);
    }

    for (int j = 0; j < 1000; j++) {
        CBlockIndex *p1 = &blocks[m_rng.randrange(10000)];
        CBlockIndex *p2 = &blocks[m_rng.randrange(10000)];
        CBlockIndex *p3 = &blocks[m_rng.randrange(10000)];

        int64_t tdiff = GetBlockProofEquivalentTime(*p1, *p2, *p3, chainParams->GetConsensus());
        BOOST_CHECK_EQUAL(tdiff, p1->GetBlockTime() - p2->GetBlockTime());
    }
}

void sanity_check_chainparams(const ArgsManager& args, ChainType chain_type)
{
    const auto chainParams = CreateChainParams(args, chain_type);
    const auto consensus = chainParams->GetConsensus();

    // hash genesis is correct
    BOOST_CHECK_EQUAL(consensus.hashGenesisBlock, chainParams->GenesisBlock().GetHash());

    // target timespan is an even multiple of spacing
    BOOST_CHECK_EQUAL(consensus.nPowTargetTimespan % consensus.nPowTargetSpacing, 0);

    // genesis nBits is positive, doesn't overflow and is lower than powLimit
    arith_uint256 pow_compact;
    bool neg, over;
    pow_compact.SetCompact(chainParams->GenesisBlock().nBits, &neg, &over);
    BOOST_CHECK(!neg);
    BOOST_CHECK(pow_compact != 0);
    BOOST_CHECK(!over);
    BOOST_CHECK(UintToArith256(consensus.powLimit) >= pow_compact);

    // DNDcoin: LWMA-1 caps a solve time at 6*T, so its largest intermediate value is 6 * powLimit -- see pow.cpp
    if (!consensus.fPowNoRetargeting) {
        BOOST_CHECK(consensus.nLwmaAveragingWindow > 0);
        arith_uint256 targ_max{UintToArith256(uint256{"ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff"})};
        targ_max /= 6;
        BOOST_CHECK(UintToArith256(consensus.powLimit) < targ_max);
    }
}

BOOST_AUTO_TEST_CASE(ChainParams_MAIN_sanity)
{
    sanity_check_chainparams(*m_node.args, ChainType::MAIN);
}

BOOST_AUTO_TEST_CASE(ChainParams_REGTEST_sanity)
{
    sanity_check_chainparams(*m_node.args, ChainType::REGTEST);
}

BOOST_AUTO_TEST_CASE(ChainParams_TESTNET_sanity)
{
    sanity_check_chainparams(*m_node.args, ChainType::TESTNET);
}

BOOST_AUTO_TEST_CASE(ChainParams_TESTNET4_sanity)
{
    sanity_check_chainparams(*m_node.args, ChainType::TESTNET4);
}

BOOST_AUTO_TEST_CASE(ChainParams_SIGNET_sanity)
{
    sanity_check_chainparams(*m_node.args, ChainType::SIGNET);
}

BOOST_AUTO_TEST_CASE(pow_known_hash)
{
    // yespower has separate code for processors with and without SSE2. If they disagreed, the network would split.
    CBlockHeader header;
    header.nVersion = 0x20000000;
    header.hashPrevBlock = uint256::ONE;
    header.hashMerkleRoot = uint256{0x5a};
    header.nTime = 1798675200;
    header.nBits = 0x1f00ffff;
    header.nNonce = 0x01020304;
    BOOST_CHECK_EQUAL(header.GetPoWHash().GetHex(), "f846d976052527863fc8adc19b5162cdeba399a33cec467f8b8cbf65584bda6c");
}

BOOST_AUTO_TEST_CASE(pow_scratch_same_hash)
{
    // Miners pass their own work area; the result must not depend on it or on its previous use.
    PoWScratch scratch;
    const auto params{CreateChainParams(*m_node.args, ChainType::MAIN)};
    CBlockHeader header{static_cast<const CBlockHeader&>(params->GenesisBlock())};
    for (int i{0}; i < 20; ++i) {
        header.nNonce += 0x10001;
        header.nTime += i;
        BOOST_CHECK_EQUAL(header.GetPoWHash(scratch), header.GetPoWHash());
    }
}

BOOST_AUTO_TEST_SUITE_END()
