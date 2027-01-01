#!/usr/bin/env bash
# DNDcoin: start the local node if needed and mine to the wallet "main".
#
#   bash mine.sh [threads] [network] [force]
#       threads: 8 by default; network: testnet (default) or main
#       force:   mine without other nodes; only for the first node of a network
#   Stop with Ctrl+C. The node keeps running; stop it with: dndcoin-cli -testnet stop
set -euo pipefail

THREADS="${1:-8}"
NET="${2:-testnet}"
FORCE="${3:-}"
BIN="${BIN:-$HOME/dndcoin/build/bin}"
EXTRA=()
[ -n "${DATADIR:-}" ] && EXTRA+=("-datadir=$DATADIR")

case "$NET" in
    testnet) EXTRA+=(-testnet) ;;
    main) ;;
    *) echo "unknown network: $NET (use testnet or main)"; exit 1 ;;
esac

if ! "$BIN/dndcoin-cli" ${EXTRA[@]+"${EXTRA[@]}"} getblockcount >/dev/null 2>&1; then
    "$BIN/dndcoind" ${EXTRA[@]+"${EXTRA[@]}"} -daemon >/dev/null
fi
exec "$BIN/dndcoin-cli" ${EXTRA[@]+"${EXTRA[@]}"} "-mine=$THREADS" ${FORCE:+force}
