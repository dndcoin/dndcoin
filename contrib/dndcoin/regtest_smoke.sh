#!/usr/bin/env bash
# DNDcoin smoke test on regtest (a private network on this computer only):
# start a node, make a wallet, mine 101 blocks, send coins, mine them in, stop.
set -euo pipefail

BIN="${BIN:-$HOME/dndcoin/build/bin}"
DIR="$(mktemp -d "$HOME/.dndcoin-smoke.XXXXXX")"
D="$BIN/dndcoind"
CLI=("$BIN/dndcoin-cli" -regtest "-datadir=$DIR")

cleanup() { "${CLI[@]}" stop >/dev/null 2>&1 || true; sleep 2; rm -rf "$DIR"; }
trap cleanup EXIT

"$D" -regtest "-datadir=$DIR" -daemon -fallbackfee=0.0001 -listen=0
"${CLI[@]}" -rpcwait getblockchaininfo | grep -E '"chain"|"blocks"|"bestblockhash"'

"${CLI[@]}" createwallet smoke >/dev/null
ADDR="$("${CLI[@]}" getnewaddress)"
echo "new address: $ADDR   (DNDcoin regtest addresses start with rdnd1)"

"${CLI[@]}" generatetoaddress 101 "$ADDR" >/dev/null
echo "height after mining: $("${CLI[@]}" getblockcount)"
echo "balance (one mature 50 DNDC reward): $("${CLI[@]}" getbalance)"

TO="$("${CLI[@]}" getnewaddress)"
TXID="$("${CLI[@]}" sendtoaddress "$TO" 12.5)"
"${CLI[@]}" generatetoaddress 1 "$ADDR" >/dev/null
echo "sent 12.5 DNDC, tx $TXID, confirmations: $("${CLI[@]}" gettransaction "$TXID" | grep -m1 '"confirmations"')"
echo "difficulty: $("${CLI[@]}" getdifficulty)"
echo "OK: regtest chain works"
