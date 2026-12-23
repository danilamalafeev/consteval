# 04_segtree_lazy

## Problem

Maintain a 0-indexed array of `n` signed 64-bit integers supporting lazy range assignment, lazy range addition, range sum queries, and prefix threshold search (`findx`).

## Interface

Defined in `interface.hpp` inside `namespace TASK_NS` (defaults to `cand`):

```cpp
struct Context;

Context* create(const int64_t* a, size_t n);
int64_t apply_op(Context* ctx, uint32_t op, int32_t l, int32_t r, int64_t x);
void destroy(Context* ctx);
```

## Contract

- `create(a, n)`: initializes a context from `a[0 .. n - 1]`. If `n == 0`, `a` may be `nullptr`; return either a valid non-null handle or `nullptr`, and ensure `apply_op`/`destroy` handle it safely.
- `op == 0` (assign): set `a[i] = x` for all `l <= i <= r` (0-indexed inclusive). Return `0`. (`x != INT64_MAX / 2`.)
- `op == 1` (add): add `x` to `a[i]` for all `l <= i <= r`. Return `0`.
- `op == 2` (sum): return `sum_{i=l}^{r} a[i]`. For `n == 0` or `l > r`, return `0`.
- `op == 3` (findx): assuming all current elements are `>= 0`, return the smallest 0-based index `idx` such that `sum_{i=0}^{idx} a[i] > x`, or `n` if the total sum is `<= x`. For `n == 0`, return `0`.
- `destroy(ctx)`: frees all memory allocated by `create` (zero leaks).
- Values stay within `int64_t` range without overflow.
- Memory limit during benchmark: `peak_bytes <= 128 * n + 65536` (tracked via `operator new`/`delete`).

## Evaluation

Run `bash public/dev_check.sh` for local ASan/UBSan verification and `-O3` benchmarking.
The hidden harness checks exhaustive/edge/stress tests, exact-size ASan bounds, memory limit + zero leaks, and separate build + dependent-query latency timings.
