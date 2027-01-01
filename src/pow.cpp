// Copyright (c) 2009-2010 Satoshi Nakamoto
// Copyright (c) 2009-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <pow.h>

#include <arith_uint256.h>
#include <chain.h>
#include <primitives/block.h>
#include <uint256.h>
#include <util/check.h>

#include <algorithm>

/**
 * DNDcoin: per-block difficulty adjustment, LWMA-1 by zawy12 (MIT licence),
 * https://github.com/zawy12/difficulty-algorithms/issues/3
 *
 * The next target is the average target of the last N blocks multiplied by their
 * linearly weighted solve time (recent blocks weigh more) relative to the target
 * spacing. It reacts within a few blocks when miners join or leave, which Bitcoin's
 * once-per-2016-blocks retarget cannot do on a small network.
 */
static unsigned int Lwma1NextWorkRequired(const CBlockIndex* pindexLast, const Consensus::Params& params)
{
    const int64_t T = params.nPowTargetSpacing;
    const int64_t N = params.nLwmaAveragingWindow;
    const int64_t k = N * (N + 1) * T / 2;
    const int64_t height = pindexLast->nHeight;
    const arith_uint256 pow_limit = UintToArith256(params.powLimit);

    // Not enough history yet: the first N blocks are mined at the minimum difficulty.
    if (height < N) return pow_limit.GetCompact();

    arith_uint256 avg_target;
    int64_t sum_weighted_solvetimes = 0;
    int64_t previous_timestamp = pindexLast->GetAncestor(height - N)->GetBlockTime();

    for (int64_t i = height - N + 1, j = 1; i <= height; ++i, ++j) {
        const CBlockIndex* block = pindexLast->GetAncestor(i);
        // Out-of-order timestamps are treated as 1-second solves; this is the safe
        // way to prevent negative solve times (do not clamp the solve time instead).
        const int64_t this_timestamp = block->GetBlockTime() > previous_timestamp ? block->GetBlockTime() : previous_timestamp + 1;
        // A 6*T cap stops one very long solve time from collapsing the difficulty.
        const int64_t solvetime = std::min(6 * T, this_timestamp - previous_timestamp);
        previous_timestamp = this_timestamp;

        sum_weighted_solvetimes += solvetime * j;

        arith_uint256 target;
        target.SetCompact(block->nBits);
        avg_target += target / arith_uint256(uint64_t(N)) / arith_uint256(uint64_t(k)); // dividing by k first avoids overflow
    }

    arith_uint256 next_target = avg_target * arith_uint256(uint64_t(sum_weighted_solvetimes));
    if (next_target > pow_limit || next_target == 0) next_target = pow_limit;
    return next_target.GetCompact();
}

unsigned int GetNextWorkRequired(const CBlockIndex* pindexLast, const CBlockHeader *pblock, const Consensus::Params& params)
{
    assert(pindexLast != nullptr);
    // DNDcoin: regtest keeps a fixed difficulty, every other network uses LWMA-1.
    if (params.fPowNoRetargeting) return pindexLast->nBits;
    return Lwma1NextWorkRequired(pindexLast, params);
}

// Bitcoin's 2016-block retarget, no longer used for DNDcoin consensus; kept because
// unit tests and tools call it directly.
unsigned int CalculateNextWorkRequired(const CBlockIndex* pindexLast, int64_t nFirstBlockTime, const Consensus::Params& params)
{
    if (params.fPowNoRetargeting)
        return pindexLast->nBits;

    // Limit adjustment step
    int64_t nActualTimespan = pindexLast->GetBlockTime() - nFirstBlockTime;
    if (nActualTimespan < params.nPowTargetTimespan/4)
        nActualTimespan = params.nPowTargetTimespan/4;
    if (nActualTimespan > params.nPowTargetTimespan*4)
        nActualTimespan = params.nPowTargetTimespan*4;

    // Retarget
    const arith_uint256 bnPowLimit = UintToArith256(params.powLimit);
    arith_uint256 bnNew;

    // Special difficulty rule for Testnet4
    if (params.enforce_BIP94) {
        // Here we use the first block of the difficulty period. This way
        // the real difficulty is always preserved in the first block as
        // it is not allowed to use the min-difficulty exception.
        int nHeightFirst = pindexLast->nHeight - (params.DifficultyAdjustmentInterval()-1);
        const CBlockIndex* pindexFirst = pindexLast->GetAncestor(nHeightFirst);
        bnNew.SetCompact(pindexFirst->nBits);
    } else {
        bnNew.SetCompact(pindexLast->nBits);
    }

    bnNew *= nActualTimespan;
    bnNew /= params.nPowTargetTimespan;

    if (bnNew > bnPowLimit)
        bnNew = bnPowLimit;

    return bnNew.GetCompact();
}

// Check that on difficulty adjustments, the new difficulty does not increase
// or decrease beyond the permitted limits.
bool PermittedDifficultyTransition(const Consensus::Params& params, int64_t height, uint32_t old_nbits, uint32_t new_nbits)
{
    if (params.fPowAllowMinDifficultyBlocks) return true;

    // DNDcoin: with LWMA-1 the target changes after every block, so Bitcoin's
    // "only every 2016 blocks, at most 4x" rule does not apply. Every header's
    // nBits is still checked exactly against GetNextWorkRequired() on acceptance.
    if (!params.fPowNoRetargeting) return true;

    if (height % params.DifficultyAdjustmentInterval() == 0) {
        int64_t smallest_timespan = params.nPowTargetTimespan/4;
        int64_t largest_timespan = params.nPowTargetTimespan*4;

        const arith_uint256 pow_limit = UintToArith256(params.powLimit);
        arith_uint256 observed_new_target;
        observed_new_target.SetCompact(new_nbits);

        // Calculate the largest difficulty value possible:
        arith_uint256 largest_difficulty_target;
        largest_difficulty_target.SetCompact(old_nbits);
        largest_difficulty_target *= largest_timespan;
        largest_difficulty_target /= params.nPowTargetTimespan;

        if (largest_difficulty_target > pow_limit) {
            largest_difficulty_target = pow_limit;
        }

        // Round and then compare this new calculated value to what is
        // observed.
        arith_uint256 maximum_new_target;
        maximum_new_target.SetCompact(largest_difficulty_target.GetCompact());
        if (maximum_new_target < observed_new_target) return false;

        // Calculate the smallest difficulty value possible:
        arith_uint256 smallest_difficulty_target;
        smallest_difficulty_target.SetCompact(old_nbits);
        smallest_difficulty_target *= smallest_timespan;
        smallest_difficulty_target /= params.nPowTargetTimespan;

        if (smallest_difficulty_target > pow_limit) {
            smallest_difficulty_target = pow_limit;
        }

        // Round and then compare this new calculated value to what is
        // observed.
        arith_uint256 minimum_new_target;
        minimum_new_target.SetCompact(smallest_difficulty_target.GetCompact());
        if (minimum_new_target > observed_new_target) return false;
    } else if (old_nbits != new_nbits) {
        return false;
    }
    return true;
}

// Bypasses the actual proof of work check during fuzz testing with a simplified validation checking whether
// the most significant bit of the last byte of the hash is set.
bool CheckProofOfWork(uint256 hash, unsigned int nBits, const Consensus::Params& params)
{
    if (EnableFuzzDeterminism()) return (hash.data()[31] & 0x80) == 0;
    return CheckProofOfWorkImpl(hash, nBits, params);
}

std::optional<arith_uint256> DeriveTarget(unsigned int nBits, const uint256 pow_limit)
{
    bool fNegative;
    bool fOverflow;
    arith_uint256 bnTarget;

    bnTarget.SetCompact(nBits, &fNegative, &fOverflow);

    // Check range
    if (fNegative || bnTarget == 0 || fOverflow || bnTarget > UintToArith256(pow_limit))
        return {};

    return bnTarget;
}

bool CheckProofOfWorkImpl(uint256 hash, unsigned int nBits, const Consensus::Params& params)
{
    auto bnTarget{DeriveTarget(nBits, params.powLimit)};
    if (!bnTarget) return false;

    // Check proof of work matches claimed amount
    if (UintToArith256(hash) > bnTarget)
        return false;

    return true;
}
