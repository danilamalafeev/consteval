#!/usr/bin/env bash
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CXX="${CXX:-clang++}"
NATIVE_FLAG=""
if [[ "${1:-}" == "--march-native" ]]; then
  if printf 'int f(int x){return x+1;}\n' | "$CXX" -std=c++20 -x c++ - -march=native -c -o /dev/null 2>/dev/null; then
    NATIVE_FLAG="-march=native"
  elif printf 'int f(int x){return x+1;}\n' | "$CXX" -std=c++20 -x c++ - -mcpu=native -c -o /dev/null 2>/dev/null; then
    NATIVE_FLAG="-mcpu=native"
  fi
fi

TMP="$(mktemp -d "${TMPDIR:-/tmp}/dijkstra_dev.XXXXXX")"
trap 'rm -rf "$TMP"' EXIT

VFLAGS=(-std=c++20 -O1 -g -fno-lto -fsanitize=address,undefined -fno-sanitize-recover=all -I"$DIR")
"$CXX" "${VFLAGS[@]}" -DTASK_NS=ref -c "$DIR/ref.cpp" -o "$TMP/v_ref.o"
"$CXX" "${VFLAGS[@]}" -DTASK_NS=cand -c "$DIR/cand.cpp" -o "$TMP/v_cand.o"
"$CXX" "${VFLAGS[@]}" -c "$DIR/dev_verify.cpp" -o "$TMP/v_main.o"
"$CXX" "${VFLAGS[@]}" "$TMP/v_main.o" "$TMP/v_ref.o" "$TMP/v_cand.o" -o "$TMP/dev_verify"
"$TMP/dev_verify"

BFLAGS=(-std=c++20 -O3 -fno-lto -DNDEBUG -I"$DIR")
if [[ -n "$NATIVE_FLAG" ]]; then
  BFLAGS+=("$NATIVE_FLAG")
fi
"$CXX" "${BFLAGS[@]}" -DTASK_NS=ref -c "$DIR/ref.cpp" -o "$TMP/b_ref.o"
"$CXX" "${BFLAGS[@]}" -DTASK_NS=cand -c "$DIR/cand.cpp" -o "$TMP/b_cand.o"
"$CXX" "${BFLAGS[@]}" -c "$DIR/dev_bench.cpp" -o "$TMP/b_main.o"
"$CXX" "${BFLAGS[@]}" "$TMP/b_main.o" "$TMP/b_ref.o" "$TMP/b_cand.o" -o "$TMP/dev_bench"
"$TMP/dev_bench"
