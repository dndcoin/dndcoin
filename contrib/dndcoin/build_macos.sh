#!/usr/bin/env bash
# DNDcoin: build the programs for miners on a Mac and pack them. Works with the bash that comes with macOS.
#
#   bash contrib/dndcoin/build_macos.sh [name]      the archive lands in dndcoin-release/ next to the source folder
#
# Needs: Xcode command line tools and CMake. TESTS=ON also builds the unit tests.
# The programs use only libraries that are part of macOS 14 and newer.
set -euo pipefail

NAME="${1:-dndcoin-testnet-1}"
SRC="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="$(dirname "$SRC")/dndcoin-release"
JOBS="${JOBS:-$(sysctl -n hw.ncpu)}"
TESTS="${TESTS:-OFF}"
case "$(uname -m)" in
    arm64) ARCH=apple-silicon ;;
    x86_64) ARCH=intel ;;
    *) echo "unknown processor: $(uname -m)"; exit 1 ;;
esac
TARGETS=(bitcoind bitcoin-cli)
[ "$TESTS" = ON ] && TARGETS+=(test_bitcoin)
cd "$SRC"

echo "== libraries"
make -C depends NO_QT=1 NO_QR=1 NO_ZMQ=1 NO_USDT=1 NO_IPC=1 -j"$JOBS"
HOST="$(./depends/config.guess)"; HOST="$(./depends/config.sub "$HOST")"

echo "== programs"
cmake -B build -S . --toolchain "depends/$HOST/toolchain.cmake" -DBUILD_TESTS="$TESTS" -DBUILD_BITCOIN_BIN=OFF \
    -DENABLE_IPC=OFF -DENABLE_EXTERNAL_SIGNER=OFF -DWITH_CCACHE=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$JOBS" --target "${TARGETS[@]}"

echo "== packing"
PKG="$SRC/contrib/dndcoin/package"
STAGE="$(mktemp -d)"
trap 'rm -rf "$STAGE"' EXIT
D="$STAGE/$NAME-mac-$ARCH"
mkdir -p "$D/bin" "$D/licenses" "$OUT"
cp COPYING "$PKG/common/"README-*.txt "$D/"
{ sed -n '/^\/\*-/,/\*\//p' src/crypto/yespower/yespower-opt.c; sed -n '/^\/\*-/,/\*\//p' src/crypto/yespower/sha256.c; } > "$D/licenses/yespower.txt"
cp src/leveldb/LICENSE "$D/licenses/leveldb.txt"
cp src/crc32c/LICENSE "$D/licenses/crc32c.txt"
cp src/secp256k1/COPYING "$D/licenses/secp256k1.txt"
for P in dndcoind dndcoin-cli; do
    strip -o "$D/bin/$P" "build/bin/$P"
    codesign --force --sign - "$D/bin/$P" # local signature: Apple processors do not run programs without one
    chmod 755 "$D/bin/$P"
done
for F in "$PKG/linux/"*.sh; do install -m 755 "$F" "$D/$(basename "$F" .sh).command"; done
FILE="$NAME-mac-$ARCH.tar.gz"
COPYFILE_DISABLE=1 tar -C "$STAGE" --uid 0 --gid 0 --uname "" --gname "" -czf "$OUT/$FILE" "$NAME-mac-$ARCH"
cd "$OUT"
shasum -a 256 "$FILE" | tee "$FILE.sha256"
