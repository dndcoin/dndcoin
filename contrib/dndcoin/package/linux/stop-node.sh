#!/bin/sh
# DNDcoin: stops mining and the node.
cd "$(dirname "$0")/bin" || exit 1
./dndcoin-cli -testnet stop
