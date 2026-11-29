@echo off
chcp 65001 >nul
echo Building Royal Emerald No-Limit Texas Hold'em Casino (C++17)...
g++ -std=c++17 -O2 poker_holdem_casino.cpp -lws2_32 -o poker_holdem_casino.exe
if %ERRORLEVEL% NEQ 0 (
    echo [ERROR] g++ build failed. Please ensure MinGW-w64 g++ is in PATH.
    pause
    exit /b 1
)
echo Launching Casino GUI Server...
poker_holdem_casino.exe
