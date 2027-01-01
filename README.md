# DNDcoin (DNDC)

A proof-of-work cryptocurrency with its own network, based on [Bitcoin Core](https://github.com/bitcoin/bitcoin) v32.2.
Website: https://dndcoin.org

> **Status: test network, not launched yet.** The main network is closed in the code and there are no public nodes yet.
> Test coins are worth nothing and will not move to the main network.

DNDcoin is an independent project. It is not affiliated with or endorsed by the Bitcoin Core developers.

## Like Bitcoin

10-minute blocks, 50 DNDC per block, halving every 210,000 blocks, about 21 million coins in total, no premine,
SegWit and Taproot from the first block.

## Different from Bitcoin

| | DNDcoin | Why |
|---|---|---|
| Mining | [yespower 1.0](https://www.openwall.com/yespower/) (N=2048, r=32, own personalization) | mined on ordinary processors; Bitcoin farms cannot take over a small network |
| Difficulty | adjusted after every block (LWMA, 45 blocks) | the chain does not get stuck when a large miner leaves |
| Block time limit | at most 20 minutes ahead of the clock | makes it harder to manipulate the difficulty |

Block ids are still SHA-256d. All network parameters: [ПАРАМЕТРЫ.md](ПАРАМЕТРЫ.md) (in Russian).

## Build and mine

Linux (Ubuntu 24.04, also inside WSL on Windows):

```bash
bash contrib/dndcoin/build_wsl.sh        # installs packages, builds in ~/dndcoin
bash contrib/dndcoin/mine.sh             # starts a test network node and mines, Ctrl+C stops mining
```

macOS 14 or newer, with the Xcode command line tools and CMake: `bash contrib/dndcoin/build_macos.sh`

The miner is built in: `dndcoin-cli -testnet -mine=4`. It starts when the node has found other nodes and caught up.

## Checks

- `contrib/dndcoin/regtest_smoke.sh`: a private network, mining, a transfer.
- `contrib/dndcoin/miner_test.sh`: the miner on two nodes.
- Unit tests: `ctest --test-dir build`. 14 suites still fail because they contain Bitcoin's own addresses, keys and
  block data. They are listed in [ПАРАМЕТРЫ.md](ПАРАМЕТРЫ.md).

The code has not had an independent security audit. The files in [doc/](doc) come from Bitcoin Core and describe Bitcoin.

## License

MIT, see [COPYING](COPYING). Bitcoin Core is the work of the Bitcoin Core developers. yespower is by Alexander Peslyak
and Colin Percival, BSD license, see the files in `src/crypto/yespower`.

The commit "Import Bitcoin Core v32.2" is the unchanged source of that release, so the commits after it show exactly
what DNDcoin changed.

---

## По-русски

DNDcoin — криптовалюта со своей сетью на коде Bitcoin Core. Экономика как у Bitcoin: 50 DNDC за блок, блок раз
в 10 минут, около 21 миллиона монет, без премайна. Отличия: майнинг на обычных процессорах (yespower) и пересчёт
сложности после каждого блока.

**Сейчас это тестовая сеть.** Её монеты ничего не стоят. Основная сеть ещё не запущена.

Сборка и запуск: [СБОРКА.md](СБОРКА.md). Все параметры и что ещё не сделано: [ПАРАМЕТРЫ.md](ПАРАМЕТРЫ.md).
