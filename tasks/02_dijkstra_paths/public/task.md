# 02_dijkstra_paths

Compute single-source shortest path distances in a directed graph with non-negative edge weights for multiple query sources (0-indexed).

## Signature

```cpp
void solve_dijkstra_multi(size_t n, size_t m, const int32_t* u,
                          const int32_t* v, const int64_t* w,
                          const int32_t* sources, size_t k, int64_t* out_dist);
```

## Contract

- Vertices are in `[0, n)`; edge endpoints `u[i], v[i]` and query sources `sources[si]` are in `[0, n)`.
- Edge weights satisfy `0 <= w[i] <= 10^12`; all reachable shortest path distances are `< 2 * 10^18`.
- Self-loops (`u[i] == v[i]`), parallel edges, and zero-weight edges are allowed.
- If `n == 0` or `k == 0`, return immediately without writing to `out_dist`.
- Write `k * n` values to `out_dist`: `out_dist[si * n + node]` is the shortest distance from `sources[si]` to `node`, or `2000000000000000000LL` (`2e18`) if `node` is unreachable from `sources[si]`.

## Rules

- Edit only `cand.cpp`. Keep all code inside `namespace TASK_NS`.
- Single-threaded, no filesystem/process/syscalls, no references to `ref::`.
- Verify locally with `./dev_check.sh` (supports optional `--march-native`).
