#!/usr/bin/env bash
# The menu on the PC, to look at it: http://127.0.0.1:9320/
set -euo pipefail
cd "$(dirname "$0")/.."
tools/assets.sh
clang++ -std=c++20 -O1 -Wall -Wextra -static host/menu_test.cpp src/menu.cpp src/own.cpp build/assets.cpp -o build/host/menu.exe -lws2_32
exec timeout "${1:-600}" build/host/menu.exe serve
