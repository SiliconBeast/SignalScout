#!/usr/bin/env bash
# Browser simulator: SignalOS compiled to WebAssembly with Zig's clang
# (pip install ziglang). Output: web/signalos.wasm next to web/index.html.
# Serve web/ with any static server (python3 -m http.server -d web).
set -euo pipefail
cd "$(dirname "$0")/.."
L=firmware/lib
python3 -m ziglang c++ -target wasm32-wasi -Os -s -std=c++17 -fno-exceptions -fno-rtti -mexec-model=reactor \
  -Ifirmware/include -I$L/ss_core -I$L/ss_services -I$L/ss_gfx -I$L/ss_os -I$L/ss_mock \
  -Wl,-z,stack-size=524288 -Wl,--initial-memory=8388608 -Wl,--max-memory=67108864 \
  $L/ss_core/*.cpp $L/ss_services/*.cpp $L/ss_gfx/*.cpp $L/ss_os/*.cpp firmware/src/web/main.cpp -o web/signalos.wasm
ls -la web/signalos.wasm
