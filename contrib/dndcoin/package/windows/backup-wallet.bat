@echo off
rem DNDcoin: copies the wallet "main" next to this file. The node must be running.
setlocal
set FILE=%~dp0wallet-backup.dat
if exist "%FILE%" (
    echo There is a backup already: "%FILE%"
    echo Move it to a safe place first, then run this again.
    pause
    exit /b 1
)
"%~dp0bin\dndcoin-cli.exe" -testnet -rpcwallet=main backupwallet "%FILE%"
if errorlevel 1 (echo Backup failed. Is the node running?) else (echo Saved: "%FILE%". Keep a copy on a USB stick. Never show it to anyone.)
pause
