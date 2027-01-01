@echo off
rem DNDcoin: stops mining and the node.
"%~dp0bin\dndcoin-cli.exe" -testnet stop
pause
