// Copyright (c) 2009-2010 Satoshi Nakamoto
// Copyright (c) 2009-present The Bitcoin Core developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <primitives/block.h>

#include <crypto/common.h>
#include <crypto/yespower/yespower.h>
#include <hash.h>
#include <tinyformat.h>

#include <cstdlib>
#include <cstring>
#include <memory>
#include <sstream>

uint256 CBlockHeader::GetHash() const
{
    return (HashWriter{} << *this).GetHash();
}

static uint256 PoWHash(const CBlockHeader& block, yespower_local_t* local)
{
    static const char pers[] = "DNDcoin";
    static const yespower_params_t params{YESPOWER_1_0, 2048, 32,
                                          reinterpret_cast<const uint8_t*>(pers), sizeof(pers) - 1};

    // The same 80 bytes as the network serialization of the header.
    unsigned char header[80];
    WriteLE32(header, static_cast<uint32_t>(block.nVersion));
    std::memcpy(header + 4, block.hashPrevBlock.data(), 32);
    std::memcpy(header + 36, block.hashMerkleRoot.data(), 32);
    WriteLE32(header + 68, block.nTime);
    WriteLE32(header + 72, block.nBits);
    WriteLE32(header + 76, block.nNonce);

    uint256 hash;
    static_assert(sizeof(yespower_binary_t) == 32);
    auto* out{reinterpret_cast<yespower_binary_t*>(hash.data())};
    const int rc{local ? yespower(local, header, sizeof(header), &params, out) :
                         yespower_tls(header, sizeof(header), &params, out)};
    if (rc != 0) {
        // Only fails if the 8 MiB work area (128 * N * r) cannot be allocated: no safe way to continue.
        std::abort();
    }
    return hash;
}

struct PoWScratch::Region {
    yespower_local_t local;
};

PoWScratch::PoWScratch() : m_region{std::make_unique<Region>()} { yespower_init_local(&m_region->local); }
PoWScratch::~PoWScratch() { yespower_free_local(&m_region->local); }

uint256 CBlockHeader::GetPoWHash() const { return PoWHash(*this, nullptr); }
uint256 CBlockHeader::GetPoWHash(PoWScratch& scratch) const { return PoWHash(*this, &scratch.m_region->local); }

std::string CBlock::ToString() const
{
    std::stringstream s;
    s << strprintf("CBlock(hash=%s, ver=0x%08x, hashPrevBlock=%s, hashMerkleRoot=%s, nTime=%u, nBits=%08x, nNonce=%u, vtx=%u)\n",
        GetHash().ToString(),
        nVersion,
        hashPrevBlock.ToString(),
        hashMerkleRoot.ToString(),
        nTime, nBits, nNonce,
        vtx.size());
    for (const auto& tx : vtx) {
        s << "  " << tx->ToString() << "\n";
    }
    return s.str();
}
