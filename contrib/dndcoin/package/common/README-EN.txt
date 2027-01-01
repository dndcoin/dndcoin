DNDcoin (DNDC) - node and miner, TEST NETWORK
https://dndcoin.org

This is a test network. Its coins are worth nothing and will not move to the main network.


START MINING

Windows: unpack the whole archive and double-click start-mining.bat
Linux:   tar xzf dndcoin-....tar.gz, then ./start-mining.sh
Mac:     unpack the archive and double-click start-mining.command
         (on a Mac the files end with .command instead of .sh)

It starts the node, creates the wallet "main" and mines to it.
The screen shows the speed, block height, blocks you found and the balance.
Stop mining with Ctrl+C. The node keeps running and helps the network.
Stop the node with stop-node.bat or ./stop-node.sh

By default half of the processor threads are used, at most 8.
To choose: start-mining.bat 4 or ./start-mining.sh 4
More threads are not always faster: the speed is limited by memory.


WHAT THE SCREEN SAYS

waiting for peers  the node is looking for other nodes
syncing            the node is catching up, mining starts by itself
mining             mining
found              blocks found by you
balance            coins you can spend
maturing           rewards that need 100 more blocks before they can be spent


KEEP YOUR WALLET SAFE

Make a copy with backup-wallet.bat or ./backup-wallet.sh and keep it on a USB stick.
Whoever gets this file gets the coins. If you lose it, the coins are lost and nobody
can restore them. We never ask you to send a wallet or a password.


IF IT DOES NOT WORK

- "waiting for peers" for long: check the internet and that the clock is right.
- Windows warns about an unknown publisher: the program is not signed yet.
  Compare the checksum of the archive with the one on https://dndcoin.org.
  If it differs, do not run it. There is no need to turn off Windows protection.
- macOS says it cannot verify the program: it is not registered with Apple yet.
  Compare the checksum first. If it is right, open System Settings, Privacy & Security
  and choose "Open Anyway". Do not turn off the protection of the whole Mac.
- Details are in debug.log:
    Windows: %LOCALAPPDATA%\DNDcoin\testnet3
    Linux:   ~/.dndcoin/testnet3
    Mac:     ~/Library/Application Support/DNDcoin/testnet3


Computer: 64-bit processor, 2 GB of memory. Each thread uses 8 MB.
Based on Bitcoin Core. MIT license, see COPYING.
