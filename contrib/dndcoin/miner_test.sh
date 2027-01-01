#!/usr/bin/env bash
# DNDcoin: check the built-in miner with two nodes of the test network on this computer only.
# Uses its own data folders and ports, so a running node and its wallet are not touched. Takes about a minute.
set -uo pipefail
BIN="${BIN:-$HOME/dndcoin/build/bin}"
BIN_B="${BIN_B:-$BIN}"      # the second node may come from another build
RUN="${RUN:-}"            # e.g. RUN=wine for the Windows version
EXE="${EXE:-}"            # e.g. EXE=.exe
DIR="$(mktemp -d "$HOME/.dndcoin-miner-test.XXXXXX")"
P=${PORT_BASE:-29800}
BLOCK_WAIT=${BLOCK_WAIT:-150} # seconds to wait for the first block; slow computers need more
FAIL=0
path() { if [ -n "$RUN" ]; then winepath -w "$1" 2>/dev/null; else echo "$1"; fi; }
A=("-testnet" "-datadir=$(mkdir -p "$DIR/a"; path "$DIR/a")" "-rpcport=$((P+2))")
B=("-testnet" "-datadir=$(mkdir -p "$DIR/b"; path "$DIR/b")" "-rpcport=$((P+4))")
cliA() { $RUN "$BIN/dndcoin-cli$EXE" "${A[@]}" "$@" 2>&1 | tr -d '\r'; }
cliB() { $RUN "$BIN_B/dndcoin-cli$EXE" "${B[@]}" "$@" 2>&1 | tr -d '\r'; }
check() { if eval "$2"; then echo "ok    $1"; else echo "FAIL  $1"; FAIL=1; fi; }
state() { "$1" getminerstatus | sed -n 's/.*"state": "\(.*\)",/\1/p'; }
wait_for() { local i; for i in $(seq "$1"); do eval "$2" && return 0; sleep 1; done; return 1; }
finish() { cliA stop >/dev/null; cliB stop >/dev/null; sleep 3; kill $(jobs -p) 2>/dev/null; rm -rf "$DIR"; }
trap finish EXIT

$RUN "$BIN/dndcoind$EXE" "${A[@]}" -port=$((P+1)) -bind=127.0.0.1:$((P+1)) -dnsseed=0 -printtoconsole=0 & NODE_A=$!
$RUN "$BIN_B/dndcoind$EXE" "${B[@]}" -port=$((P+3)) -bind=127.0.0.1:$((P+3)) -dnsseed=0 -printtoconsole=0 & NODE_B=$!
cliA -rpcwait -rpcwaittimeout=60 getblockcount >/dev/null; cliB -rpcwait -rpcwaittimeout=60 getblockcount >/dev/null

echo "== alone, without force"
$RUN "$BIN/dndcoin-cli$EXE" "${A[@]}" -mine=4 > "$DIR/mine1.txt" 2>&1 & M=$!
check "waits for peers"            'wait_for 20 "[ \"\$(state cliA)\" = \"waiting for peers\" ]"'
cliA stopmining >/dev/null
check "screen ends after stopmining" 'wait_for 10 "! kill -0 $M 2>/dev/null"'
check "says why"                   'grep -q "stopped by another program" "$DIR/mine1.txt"'

echo "== first node of the network"
$RUN "$BIN/dndcoin-cli$EXE" "${A[@]}" -mine=8 force > "$DIR/mine2.txt" 2>&1 & M=$!
check "state is mining"            'wait_for 20 "[ \"\$(state cliA)\" = mining ]"'
check "a block is found"           'wait_for "$BLOCK_WAIT" "[ \"\$(cliA getblockcount)\" -ge 1 ] 2>/dev/null"'
check "hash rate is measured"      'cliA getminerstatus | grep -q "\"hashrate\": [1-9]"'
cliA getminerstatus
cliB addnode "127.0.0.1:$((P+1))" onetry >/dev/null
check "second node gets the block" 'wait_for 30 "[ \"\$(cliB getblockcount)\" -ge 1 ] 2>/dev/null"'
check "same chain"                 '[ "$(cliA getblockhash 1)" = "$(cliB getblockhash 1)" ]'
if [ -z "$RUN" ]; then
    kill -INT $M
    check "Ctrl+C stops mining"    'wait_for 10 "[ \"\$(state cliA)\" = stopped ]"'
    check "node keeps running"     '[ -n "$(cliA uptime)" ]'
else cliA stopmining >/dev/null; fi

echo "== second node, without force"
$RUN "$BIN_B/dndcoin-cli$EXE" "${B[@]}" -mine=4 > "$DIR/mine3.txt" 2>&1 & M=$!
check "mines when connected"       'wait_for 75 "[ \"\$(state cliB)\" = mining ]"'
for t in 1 3 2 4; do cliB startmining "$(cliB -rpcwallet=main getnewaddress)" $t >/dev/null; done
check "restarts with new settings" 'cliB getminerstatus | grep -q "\"threads\": 4"'
check "refuses a wrong address"    '[[ "$(cliB startmining nonsense)" == *"Invalid address"* ]]'
check "refuses 0 threads"          '[[ "$(cliB startmining "$(cliB -rpcwallet=main getnewaddress)" 0)" == *"between 1 and"* ]]'
cliB stop >/dev/null
check "node stops while mining"    'wait_for 20 "! kill -0 $NODE_B 2>/dev/null"'
check "clean shutdown"             'tail -3 "$DIR/b/testnet3/debug.log" | grep -q "Shutdown done"'
check "screen notices it"          'wait_for 15 "! kill -0 $M 2>/dev/null" && grep -q "node was stopped" "$DIR/mine3.txt"'
check "no miner errors in the logs" '! grep -hE "Miner: (cannot|block .* was not)|Assertion|EXCEPTION" "$DIR"/?/testnet3/debug.log'
echo "== what the miner saw"; tr '\r' '\n' < "$DIR/mine2.txt" | grep -v '^ *$' | tail -6
[ $FAIL = 0 ] && echo "ALL OK" || { echo "SOMETHING FAILED"; tail -n 5 "$DIR"/mine?.txt; exit 1; }
