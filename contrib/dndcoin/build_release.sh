#!/usr/bin/env bash
# DNDcoin: build the programs for miners and pack them. Run in WSL Ubuntu 24.04:
#
#   bash build_release.sh [name]      archives land in dndcoin-release/ next to the source folder
#
# Needs once:  sudo apt-get install g++-mingw-w64-x86-64-posix zip
#              Zig 0.17.1 unpacked to ~/dnd-tools/zig (https://ziglang.org, check the SHA-256)
# Linux programs are static (musl libc), so one archive works on every distribution.
set -euo pipefail

NAME="${1:-dndcoin-testnet-1}"
SRC="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT="$(dirname "$SRC")/dndcoin-release"
WORK="$HOME/dndcoin"
TOOLS="$HOME/dnd-tools"
JOBS="${JOBS:-$(nproc)}"
OPTS=(-DBUILD_TESTS=OFF -DBUILD_BITCOIN_BIN=OFF -DENABLE_IPC=OFF -DENABLE_EXTERNAL_SIGNER=OFF -DWITH_CCACHE=OFF -DCMAKE_BUILD_TYPE=Release)
DEPS=(NO_QT=1 NO_QR=1 NO_ZMQ=1 NO_USDT=1 NO_IPC=1 LOG=1)

mkdir -p "$WORK" "$OUT"
rsync -a --delete --exclude '/build*' --exclude /depends/ --exclude /contrib/dndcoin/genesis/yespower_miner "$SRC/" "$WORK/"
rsync -a "$SRC/depends/" "$WORK/depends/"
cd "$WORK"

echo "== Windows"
make -C depends HOST=x86_64-w64-mingw32 "${DEPS[@]}" -j"$JOBS" >/dev/null
cmake -B build-win -S . --toolchain depends/x86_64-w64-mingw32/toolchain.cmake "${OPTS[@]}" >/dev/null
cmake --build build-win -j"$JOBS" --target bitcoind bitcoin-cli | tail -1

# Compiler wrappers around zig:
#  - it turns assertions off when optimizing, but Bitcoin Core must be built with them: -UNDEBUG;
#  - it adds its own libc, so the copy that CMake found in the zig cache is dropped.
wrapper() { # file, zig command, target
    cat > "$TOOLS/$1" <<WRAP
#!/bin/sh
for a do shift; case "\$a" in */.cache/zig/*) ;; *) set -- "\$@" "\$a" ;; esac; done
exec "$TOOLS/zig/zig" $2 -target $3 -mcpu=baseline -fno-sanitize=undefined "\$@" -UNDEBUG
WRAP
    chmod +x "$TOOLS/$1"
}
for T in ar ranlib; do printf '#!/bin/sh\nexec %s/zig/zig %s "$@"\n' "$TOOLS" "$T" > "$TOOLS/z$T"; chmod +x "$TOOLS/z$T"; done

for ARCH in x86_64 aarch64; do
    echo "== Linux $ARCH"
    wrapper $ARCH-cc cc $ARCH-linux-musl
    wrapper $ARCH-c++ c++ $ARCH-linux-musl
    make -C depends HOST=$ARCH-linux-musl CC="$TOOLS/$ARCH-cc" CXX="$TOOLS/$ARCH-c++" AR="$TOOLS/zar" RANLIB="$TOOLS/zranlib" NM=nm STRIP=true "${DEPS[@]}" -j"$JOBS" >/dev/null
    cmake -B build-$ARCH -S . --toolchain depends/$ARCH-linux-musl/toolchain.cmake "${OPTS[@]}" -DCMAKE_EXE_LINKER_FLAGS="-static -s" >/dev/null
    cmake --build build-$ARCH -j"$JOBS" --target bitcoind bitcoin-cli | tail -1
done

echo "== packing"
PKG="$SRC/contrib/dndcoin/package"
STAGE="$(mktemp -d)"
trap 'rm -rf "$STAGE"' EXIT
stage() { # folder
    mkdir -p "$1/bin" "$1/licenses"
    cp "$SRC/COPYING" "$1/"
    cp "$PKG/common/"README-*.txt "$1/"
    { sed -n '/^\/\*-/,/\*\//p' src/crypto/yespower/yespower-opt.c; sed -n '/^\/\*-/,/\*\//p' src/crypto/yespower/sha256.c; } > "$1/licenses/yespower.txt"
    cp src/leveldb/LICENSE "$1/licenses/leveldb.txt"
    cp src/crc32c/LICENSE "$1/licenses/crc32c.txt"
    cp src/secp256k1/COPYING "$1/licenses/secp256k1.txt"
}
W="$STAGE/$NAME-windows-x64"; stage "$W"
for P in dndcoind dndcoin-cli; do x86_64-w64-mingw32-strip -o "$W/bin/$P.exe" build-win/bin/$P.exe; done
for F in "$PKG/windows/"*.bat; do sed 's/\r$//; s/$/\r/' "$F" > "$W/$(basename "$F")"; done
for F in "$W/"README-*.txt; do { printf '\xef\xbb\xbf'; sed 's/$/\r/' "$F"; } > "$F.tmp"; mv "$F.tmp" "$F"; done
rm -f "$OUT/$NAME-windows-x64.zip"
(cd "$STAGE" && zip -qr -X "$OUT/$NAME-windows-x64.zip" "$NAME-windows-x64")

for PAIR in x86_64:x64 aarch64:arm64; do
    L="$STAGE/$NAME-linux-${PAIR#*:}"; stage "$L"
    cp "$TOOLS/zig/lib/libc/musl/COPYRIGHT" "$L/licenses/musl.txt"
    cp "$TOOLS/zig/lib/libcxx/LICENSE.TXT" "$L/licenses/libcxx.txt"
    install -m 755 "build-${PAIR%:*}/bin/dndcoind" "build-${PAIR%:*}/bin/dndcoin-cli" "$L/bin/"
    install -m 755 "$PKG/linux/"*.sh "$L/"
    tar -C "$STAGE" --owner=0 --group=0 --numeric-owner -czf "$OUT/$NAME-linux-${PAIR#*:}.tar.gz" "$NAME-linux-${PAIR#*:}"
done
(cd "$OUT" && sha256sum "$NAME"-* > "$NAME-SHA256SUMS.tmp" && mv "$NAME-SHA256SUMS.tmp" SHA256SUMS.txt)
ls -la "$OUT"; cat "$OUT/SHA256SUMS.txt"
