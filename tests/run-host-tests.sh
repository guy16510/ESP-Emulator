#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
g++ -std=c++17 -O2 -Itests/stubs -IAnemoia-ESP32 tests/performance_test.cpp \
  Anemoia-ESP32/mapper.cpp Anemoia-ESP32/mapper004.cpp -o "$tmp/performance-test"
"$tmp/performance-test"
