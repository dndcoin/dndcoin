# Contributing to DNDcoin

Issues and pull requests are welcome. Please keep changes small and explain why they are needed.

- Changes to the network rules (`src/kernel/chainparams.cpp`, `src/pow.cpp`, `src/primitives/block.*`,
  `src/crypto/yespower`) need a test in `src/test/pow_tests.cpp`.
- Before sending: `contrib/dndcoin/regtest_smoke.sh` and `contrib/dndcoin/miner_test.sh`.
- Code style is the one of Bitcoin Core, see `doc/developer-notes.md`.

Changes that are not specific to DNDcoin belong in Bitcoin Core: https://github.com/bitcoin/bitcoin
