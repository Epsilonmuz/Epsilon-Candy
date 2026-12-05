#!/bin/bash
# Builds web/candy.wasm from the plugin's own engine with clang + the WASI sysroot.
# Usage: web/build-wasm.sh [path-to-wasi-sysroot-dir] [path-to-libclang_rt.builtins-wasm32.a]
# CI downloads both from https://github.com/WebAssembly/wasi-sdk/releases (wasi-sdk-25).
set -euo pipefail
cd "$(dirname "$0")/.."
SYSROOT="${1:-wasi/wasi-sysroot-25.0}"
BUILTINS="${2:-wasi/libclang_rt.builtins-wasm32-wasi-25.0/libclang_rt.builtins-wasm32.a}"
CLANG="${CLANG:-clang++}"
"$CLANG" --target=wasm32-wasi --sysroot="$SYSROOT" -O3 -std=c++17 -fno-exceptions -fno-rtti \
  -mexec-model=reactor -nodefaultlibs -ISource \
  web/wasm/candy_wasm.cpp -o web/candy.wasm \
  -lc++ -lc++abi -lc "$BUILTINS" -Wl,--strip-all -Wl,--export=malloc -Wl,--export=free
ls -l web/candy.wasm
