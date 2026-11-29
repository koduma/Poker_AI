#!/usr/bin/env bash
set -e
echo "Building Royal Emerald No-Limit Texas Hold'em Casino (C++17)..."
g++ -std=c++17 -O2 poker_holdem_casino.cpp -pthread -o poker_holdem_casino
echo "Launching Casino GUI Server..."
./poker_holdem_casino
