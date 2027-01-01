@echo off
rem DNDcoin: starts the node if it is not running yet, then mines to the wallet "main".
rem To choose the number of threads: start-mining.bat 4
setlocal
set NET=-testnet
set CLI="%~dp0bin\dndcoin-cli.exe"
set THREADS=
if not "%~1"=="" set THREADS==%~1
title DNDcoin miner - test network
%CLI% %NET% getblockcount >nul 2>&1
if errorlevel 1 start "DNDcoin node" /min "%~dp0bin\dndcoind.exe" %NET%
%CLI% %NET% -mine%THREADS%
if not errorlevel 1 goto end
echo.
echo If you did not stop it yourself, see README-EN.txt, section "If it does not work".
:end
echo.
pause
