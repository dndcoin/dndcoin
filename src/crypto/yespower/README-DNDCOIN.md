# yespower in DNDcoin

Unmodified copy of yespower 1.0.1 from https://www.openwall.com/yespower/
(tarball sha256 `0e1eb612e3fa23a0b19aa5bbe944000b501b17d8bbb38cfa383a1f4376ead029`), BSD-2-Clause.

DNDcoin proof of work: `yespower(version 1.0, N = 2048, r = 32, pers = "DNDcoin")`
over the 80-byte serialized block header, see `CBlockHeader::GetPoWHash()` in
`src/primitives/block.cpp`. The result is compared to the target exactly like the
SHA-256d hash in Bitcoin. Block and transaction ids remain SHA-256d.

Only `yespower-opt.c` and `sha256.c` are compiled; `yespower-platform.c` is included
by `yespower-opt.c`. Expected outputs of the upstream self-test are in `TESTS-OK`.
