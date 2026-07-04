#!/usr/bin/env bash
# End-to-end smoke test for the Virtual Embedded Gateway.
#
# Rebuilds the firmware and host tools from scratch, then runs the Renode
# automated test suite. Intended for Git Bash / MSYS2 on Windows, matching
# the toolchain paths documented in the README.
#
# Usage: ./scripts/smoke-test.sh

set -e

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$REPO_ROOT"

# arm-none-eabi-gcc creates a temporary file during compilation; under Git
# Bash/MSYS, TMP/TEMP can end up pointing somewhere the compiler can't write
# to (e.g. C:\WINDOWS), so pin them explicitly.
export TMP="C:\\Users\\$(whoami)\\AppData\\Local\\Temp"
export TEMP="$TMP"
export PATH="/c/msys64/ucrt64/bin:$PATH"

echo "==> Building firmware"
cd "$REPO_ROOT/firmware"
mingw32-make.exe clean
mingw32-make.exe

echo "==> Building host tools"
cd "$REPO_ROOT/host"
gcc.exe -o tcp_bridge.exe tcp_bridge.c -lws2_32 -Wall
gcc.exe -o tcp_client.exe tcp_client.c -lws2_32 -Wall
gcc.exe -o log_parser.exe log_parser.c -Wall

echo "==> Running Renode automated tests"
cd "$REPO_ROOT"
rm -rf logs snapshots robot_output.xml log.html report.html
"/c/Program Files/Renode/renode-test.bat" renode/test.robot

echo "==> Smoke test passed"
