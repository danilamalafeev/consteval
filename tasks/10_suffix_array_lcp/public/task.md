# Task 10: Suffix Array, LCP, and Substring Queries

Build a suffix array, Kasai LCP array, and fast `O(1)`-style query structure for LCP and substring comparison over arbitrary byte strings.

## Interface (`interface.hpp`)

```cpp
struct Context;
Context* create(const char* s, size_t n, int32_t* out_sa, int32_t* out_lcp);
int32_t query_lcp(const Context* ctx, int32_t i, int32_t j);
int32_t compare_substrings(const Context* ctx, int32_t l1, int32_t r1,
                           int32_t l2, int32_t r2);
void destroy(Context* ctx);
```

## Specification

- `s` is an arbitrary byte sequence of length `n` (not null-terminated; may contain zero bytes and values `0..255`).
- `out_sa` and `out_lcp` have length `n` (for `n > 0`):
  - `out_sa[i]` is the starting index of the `i`-th lexicographically smallest suffix (unsigned byte ordering).
  - `out_lcp[i] = LCP(s[out_sa[i]..], s[out_sa[i+1]..])` for `0 <= i < n - 1`, and `out_lcp[n - 1] = 0`.
- `query_lcp(ctx, i, j)` returns the length of the longest common prefix of suffixes starting at `i` and `j` (`0 <= i, j < n`).
- `compare_substrings(ctx, l1, r1, l2, r2)` compares inclusive substrings `s[l1..r1]` and `s[l2..r2]` (`0 <= l1 <= r1 < n`, `0 <= l2 <= r2 < n`) using unsigned byte ordering, returning `-1`, `0`, or `1`.
- When `n == 0`, `create` must not dereference `s`, `out_sa`, or `out_lcp`, and returns a valid pointer (or `nullptr`). `destroy` must be safe for `nullptr` and empty contexts.

## Performance & Memory

- Benchmarks measure `build_ms` (`create` + `destroy`) and `query_ms` (a data-dependent latency chain mixing `query_lcp` and `compare_substrings` results into subsequent indices) separately. Total score uses `ref_ms / cand_ms`.
- Heap allocations are tracked in the hidden benchmark and must stay within the memory limit (`>= 1.5x` reference peak, `164 * n + 65536` bytes).
- Avoid forbidden headers/APIs (no threading, I/O, syscalls, OpenMP, or `ref::` references).

## Local Check

```bash
./dev_check.sh
```
