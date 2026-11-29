#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
g++ -std=c++17 -O2 -Itests/stubs -IAnemoia-ESP32 tests/performance_test.cpp \
  Anemoia-ESP32/mapper.cpp Anemoia-ESP32/mapper004.cpp -o "$tmp/performance-test"
"$tmp/performance-test"

g++ -std=c++17 -O2 -g -fsanitize=address,undefined -fno-omit-frame-pointer \
  -Itests/stubs -IAnemoia-ESP32 tests/core_integration_test.cpp \
  Anemoia-ESP32/{bus,cpu6502,apu2A03,ppu2C02,cartridge,mapper,mapper000,mapper001,mapper002,mapper003,mapper004}.cpp \
  -o "$tmp/core-test"
# Mapper objects are lifetime-long in firmware; leak checking is tracked separately.
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 "$tmp/core-test"

python3 tests/check-hardware-perf.py --self-test
