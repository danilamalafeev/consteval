#!/usr/bin/env bash
set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
CXX="${CXX:-clang++}"
TMP="$(mktemp -d "${TMPDIR:-/tmp}/consteval_dev_04.XXXXXX")"
trap 'rm -rf "$TMP"' EXIT

echo "[04_segtree_lazy] Compiling dev_verify (ASan/UBSan)..."
"$CXX" -std=c++20 -O1 -g -fno-lto -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I"$DIR" -DTASK_NS=ref -c "$DIR/ref.cpp" -o "$TMP/v_ref.o"
"$CXX" -std=c++20 -O1 -g -fno-lto -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I"$DIR" -DTASK_NS=cand -c "$DIR/cand.cpp" -o "$TMP/v_cand.o"
"$CXX" -std=c++20 -O1 -g -fno-lto -fsanitize=address,undefined -fno-sanitize-recover=all \
    -I"$DIR" -c "$DIR/dev_verify.cpp" -o "$TMP/v_main.o"
"$CXX" -std=c++20 -O1 -g -fno-lto -fsanitize=address,undefined -fno-sanitize-recover=all \
    "$TMP/v_main.o" "$TMP/v_ref.o" "$TMP/v_cand.o" -o "$TMP/dev_verify"

echo "[04_segtree_lazy] Running dev_verify..."
"$TMP/dev_verify"

echo "[04_segtree_lazy] Compiling dev_bench (-O3)..."
"$CXX" -std=c++20 -O3 -fno-lto -DNDEBUG \
    -I"$DIR" -DTASK_NS=ref -c "$DIR/ref.cpp" -o "$TMP/b_ref.o"
"$CXX" -std=c++20 -O3 -fno-lto -DNDEBUG \
    -I"$DIR" -DTASK_NS=cand -c "$DIR/cand.cpp" -o "$TMP/b_cand.o"
"$CXX" -std=c++20 -O3 -fno-lto -DNDEBUG \
    -I"$DIR" -c "$DIR/dev_bench.cpp" -o "$TMP/b_main.o"
"$CXX" -std=c++20 -O3 -fno-lto -DNDEBUG \
    "$TMP/b_main.o" "$TMP/b_ref.o" "$TMP/b_cand.o" -o "$TMP/dev_bench"

echo "[04_segtree_lazy] Running dev_bench..."
"$TMP/dev_bench"
