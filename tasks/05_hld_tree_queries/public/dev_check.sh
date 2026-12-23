#!/usr/bin/env bash
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CXX="${CXX:-clang++}"
TMP="$(mktemp -d "${TMPDIR:-/tmp}/consteval_dev_05.XXXXXX")"
trap 'rm -rf "$TMP"' EXIT

echo "=== [05_hld_tree_queries] dev_verify (ASan/UBSan -O1 -g) ==="
VFLAGS=(-std=c++20 -O1 -g -fno-lto -fsanitize=address,undefined -fno-sanitize-recover=all -I"$DIR")
"$CXX" "${VFLAGS[@]}" -DTASK_NS=ref -c "$DIR/ref.cpp" -o "$TMP/v_ref.o"
"$CXX" "${VFLAGS[@]}" -DTASK_NS=cand -c "$DIR/cand.cpp" -o "$TMP/v_cand.o"
"$CXX" "${VFLAGS[@]}" -c "$DIR/dev_verify.cpp" -o "$TMP/v_main.o"
"$CXX" "${VFLAGS[@]}" "$TMP/v_main.o" "$TMP/v_ref.o" "$TMP/v_cand.o" -o "$TMP/dev_verify"
"$TMP/dev_verify"

echo "=== [05_hld_tree_queries] dev_bench (-O3 -DNDEBUG) ==="
BFLAGS=(-std=c++20 -O3 -fno-lto -DNDEBUG -I"$DIR")
"$CXX" "${BFLAGS[@]}" -DTASK_NS=ref -c "$DIR/ref.cpp" -o "$TMP/b_ref.o"
"$CXX" "${BFLAGS[@]}" -DTASK_NS=cand -c "$DIR/cand.cpp" -o "$TMP/b_cand.o"
"$CXX" "${BFLAGS[@]}" -c "$DIR/dev_bench.cpp" -o "$TMP/b_main.o"
"$CXX" "${BFLAGS[@]}" "$TMP/b_main.o" "$TMP/b_ref.o" "$TMP/b_cand.o" -o "$TMP/dev_bench"
"$TMP/dev_bench"
