#!/usr/bin/env bash
# DNDcoin: build in WSL Ubuntu with one command.
#
#   bash contrib/dndcoin/build_wsl.sh
#
# 1. installs the build packages (sudo asks for YOUR Linux password, typed by you)
# 2. mines the genesis blocks if chainparams.cpp still has placeholders
#    (this writes into the Windows folder, so the result is kept there)
# 3. copies the sources to ~/dndcoin (building on the Linux disk is much faster)
# 4. configures and builds; binaries land in ~/dndcoin/build/bin
set -euo pipefail

SRC="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
WORK="$HOME/dndcoin"
JOBS="$(nproc)"

echo "== 1/4 packages"
sudo apt-get update
sudo apt-get install -y build-essential cmake python3 libboost-dev libsqlite3-dev pkgconf rsync

echo "== 2/4 genesis"
if grep -q 'hashGenesisBlock == uint256{"0000000000000000000000000000000000000000000000000000000000000000"}' "$SRC/src/kernel/chainparams.cpp"; then
    python3 "$SRC/contrib/dndcoin/genesis/mine_genesis.py"
else
    echo "genesis already mined, skipping"
fi

echo "== 3/4 copy sources to $WORK"
mkdir -p "$WORK"
rsync -a --delete --exclude /build --exclude /contrib/dndcoin/genesis/yespower_miner "$SRC/" "$WORK/"

echo "== 4/4 build with $JOBS threads (first build takes 10-30 minutes)"
cmake -B "$WORK/build" -S "$WORK" -DENABLE_IPC=OFF -DWITH_CCACHE=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build "$WORK/build" -j"$JOBS"

echo
"$WORK/build/bin/dndcoind" -version | head -n 1
echo "Done. Binaries: $WORK/build/bin"
echo "Quick check of the whole chain on a private network:"
echo "  bash \"$SRC/contrib/dndcoin/regtest_smoke.sh\""
