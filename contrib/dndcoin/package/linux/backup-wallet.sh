#!/bin/sh
# DNDcoin: copies the wallet "main" next to this file. The node must be running.
cd "$(dirname "$0")" || exit 1
FILE="$PWD/wallet-backup.dat"
if [ -e "$FILE" ]; then
    echo "There is a backup already: $FILE"
    echo "Move it to a safe place first, then run this again."
    exit 1
fi
bin/dndcoin-cli -testnet -rpcwallet=main backupwallet "$FILE" || { echo "Backup failed. Is the node running?"; exit 1; }
chmod 600 "$FILE"
echo "Saved: $FILE. Keep a copy on a USB stick. Never show it to anyone."
