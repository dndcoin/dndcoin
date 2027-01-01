#!/usr/bin/env python3
"""Mine the DNDcoin genesis blocks and write them into src/kernel/chainparams.cpp.

    python3 mine_genesis.py --selftest   # check block serialization on Bitcoin's real genesis
    python3 mine_genesis.py --dry-run    # show what would be mined, change nothing
    python3 mine_genesis.py [net ...]    # mine (all nets by default) and patch chainparams.cpp

Genesis message, time and nBits are read from chainparams.cpp itself (the
CreateDNDcoinGenesisBlock helper and the "DNDCOIN-GENESIS <net>" markers), so this
script never disagrees with the C++ code. The nonce search runs in ./yespower_miner
(built automatically with gcc on Linux/WSL).
"""
import hashlib
import os
import re
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
CHAINPARAMS = os.path.join(ROOT, "src", "kernel", "chainparams.cpp")
YESPOWER_DIR = os.path.join(ROOT, "src", "crypto", "yespower")
MINER = os.path.join(HERE, "yespower_miner")
ZERO_PUBKEY_SCRIPT = bytes([33]) + bytes(33) + bytes([0xAC])  # <33 zero bytes> OP_CHECKSIG
COIN = 100_000_000


def sha256d(b):
    return hashlib.sha256(hashlib.sha256(b).digest()).digest()


def compact_size(n):
    if n < 0xFD:
        return bytes([n])
    if n <= 0xFFFF:
        return b"\xfd" + struct.pack("<H", n)
    return b"\xfe" + struct.pack("<I", n)


def push(data):
    """CScript << std::vector<unsigned char>"""
    n = len(data)
    if n < 0x4C:
        return bytes([n]) + data
    if n <= 0xFF:
        return b"\x4c" + bytes([n]) + data
    return b"\x4d" + struct.pack("<H", n) + data


def coinbase_tx(message, out_script, reward):
    # CScript() << 486604799 << CScriptNum(4) << message, as in CreateGenesisBlock()
    script_sig = push(struct.pack("<I", 486604799)) + push(b"\x04") + push(message.encode())
    return (
        struct.pack("<i", 1)
        + compact_size(1) + bytes(32) + struct.pack("<I", 0xFFFFFFFF)
        + compact_size(len(script_sig)) + script_sig + struct.pack("<I", 0xFFFFFFFF)
        + compact_size(1) + struct.pack("<q", reward)
        + compact_size(len(out_script)) + out_script
        + struct.pack("<I", 0)
    )


def header_prefix(merkle_raw, ntime, nbits, version=1):
    return struct.pack("<i", version) + bytes(32) + merkle_raw + struct.pack("<II", ntime, nbits)


def compact_to_target(nbits):
    exponent, mantissa = nbits >> 24, nbits & 0x007FFFFF
    return mantissa >> (8 * (3 - exponent)) if exponent <= 3 else mantissa << (8 * (exponent - 3))


def selftest():
    msg = "The Times 03/Jan/2009 Chancellor on brink of second bailout for banks"
    pubkey = bytes.fromhex(
        "04678afdb0fe5548271967f1a67130b7105cd6a828e03909a67962e0ea1f61deb6"
        "49f6bc3f4cef38c4f35504e51ec112de5c384df7ba0b8d578a4c702b6bf11d5f")
    tx = coinbase_tx(msg, push(pubkey) + b"\xac", 50 * COIN)
    merkle = sha256d(tx)
    header = header_prefix(merkle, 1231006505, 0x1D00FFFF) + struct.pack("<I", 2083236893)
    got_merkle, got_hash = merkle[::-1].hex(), sha256d(header)[::-1].hex()
    ok = (got_merkle == "4a5e1e4baab89f3a32518a88c31bc87f618f76673e2cc77ab2127b7afdeda33b"
          and got_hash == "000000000019d6689c085ae165831e934ff763ae46a2a6c172b3f1b60a8ce26f")
    print(f"Bitcoin genesis merkle {got_merkle}\nBitcoin genesis hash   {got_hash}\nserialization: {'OK' if ok else 'MISMATCH'}")
    return ok


def read_networks(src):
    m = re.search(r'CreateDNDcoinGenesisBlock\(uint32_t nTime.*?pszTimestamp = "([^"]*)"', src, re.S)
    if not m:
        raise SystemExit("genesis message not found in chainparams.cpp")
    message = m.group(1)
    nets = {}
    for mm in re.finditer(r"// DNDCOIN-GENESIS (\w+):.*?\n\s*genesis = CreateDNDcoinGenesisBlock\((\d+), (\d+), (0x[0-9a-fA-F]+)\);", src):
        nets[mm.group(1)] = {"time": int(mm.group(2)), "nonce": int(mm.group(3)), "bits": int(mm.group(4), 16)}
    return message, nets


def build_miner():
    if os.path.exists(MINER):
        return
    cmd = ["gcc", "-O2", "-pthread", f"-I{YESPOWER_DIR}", "-o", MINER, os.path.join(HERE, "yespower_miner.c"),
           os.path.join(YESPOWER_DIR, "yespower-opt.c"), os.path.join(YESPOWER_DIR, "sha256.c")]
    print("building miner:", " ".join(cmd))
    subprocess.run(cmd, check=True)
    subprocess.run([MINER, "--selftest"], check=True)


def patch(src, net, ntime, nonce, nbits, block_hash, merkle):
    pattern = re.compile(
        r"(// DNDCOIN-GENESIS " + net + r":[^\n]*\n)"
        r"(\s*)genesis = CreateDNDcoinGenesisBlock\(\d+, \d+, 0x[0-9a-fA-F]+\);\n"
        r"(\s*consensus\.hashGenesisBlock = genesis\.GetHash\(\);\n)"
        r'(\s*)assert\(consensus\.hashGenesisBlock == uint256\{"[0-9a-f]{64}"\}\);\n'
        r'(\s*)assert\(genesis\.hashMerkleRoot == uint256\{"[0-9a-f]{64}"\}\);\n')
    new, n = pattern.subn(
        lambda m: (m.group(1)
                   + f"{m.group(2)}genesis = CreateDNDcoinGenesisBlock({ntime}, {nonce}, 0x{nbits:08x});\n"
                   + m.group(3)
                   + f'{m.group(4)}assert(consensus.hashGenesisBlock == uint256{{"{block_hash}"}});\n'
                   + f'{m.group(5)}assert(genesis.hashMerkleRoot == uint256{{"{merkle}"}});\n'),
        src)
    if n != 1:
        raise SystemExit(f"marker for {net} not found exactly once")
    return new


def main(argv):
    if "--selftest" in argv:
        return 0 if selftest() else 1
    if not selftest():
        return 1
    dry = "--dry-run" in argv
    wanted = [a for a in argv if not a.startswith("--")]
    src = open(CHAINPARAMS, encoding="utf-8", newline="").read()
    message, nets = read_networks(src)
    print(f'\nmessage: "{message}"')
    threads = os.cpu_count() or 1
    for net, p in nets.items():
        if wanted and net not in wanted:
            continue
        merkle_raw = sha256d(coinbase_tx(message, ZERO_PUBKEY_SCRIPT, 50 * COIN))
        prefix = header_prefix(merkle_raw, p["time"], p["bits"])
        target = compact_to_target(p["bits"])
        print(f"\n[{net}] time={p['time']} bits=0x{p['bits']:08x} merkle={merkle_raw[::-1].hex()}")
        print(f"[{net}] target={target:064x} (~{(1 << 256) // (target + 1):,} hashes expected)")
        if dry:
            continue
        build_miner()
        out = subprocess.run([MINER, prefix.hex(), f"{target:064x}", str(threads)],
                             check=True, capture_output=True, text=True).stdout.strip()
        m = re.match(r"nonce=(\d+) powhash=([0-9a-f]{64})", out)
        if not m:
            raise SystemExit(f"unexpected miner output: {out}")
        nonce = int(m.group(1))
        block_hash = sha256d(prefix + struct.pack("<I", nonce))[::-1].hex()
        print(f"[{net}] nonce={nonce} powhash={m.group(2)}\n[{net}] block hash (id)={block_hash}")
        src = patch(src, net, p["time"], nonce, p["bits"], block_hash, merkle_raw[::-1].hex())
    if not dry:
        open(CHAINPARAMS, "w", encoding="utf-8", newline="").write(src)
        print("\nchainparams.cpp updated.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
