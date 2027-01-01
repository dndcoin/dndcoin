#!/bin/sh
# DNDcoin: starts the node if it is not running yet, then mines to the wallet "main".
# To choose the number of threads: ./start-mining.sh 4
NET=-testnet
cd "$(dirname "$0")/bin" || exit 1
if ! ./dndcoin-cli $NET getblockcount >/dev/null 2>&1; then
    ./dndcoind $NET -daemon >/dev/null || exit 1
fi
exec ./dndcoin-cli $NET "-mine${1:+=$1}"
