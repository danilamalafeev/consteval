# 01_dinic_maxflow

Compute the maximum `s`-`t` flow and a corresponding minimum `s`-`t` cut in a directed capacitated graph (0-indexed).

## Signature

```cpp
int64_t solve_maxflow_mincut(size_t n, size_t m, int32_t s, int32_t t,
                             const int32_t* u, const int32_t* v,
                             const int64_t* cap, uint8_t* out_cut);
```

## Contract

- Vertices are in `[0, n)`; edge endpoints `u[i], v[i]` are in `[0, n)`.
- Capacities satisfy `cap[i] >= 0`; the total maximum flow fits in signed `int64_t`.
- Self-loops (`u[i] == v[i]`), parallel edges, and zero-capacity edges are allowed.
- If `n == 0`, return `0` without writing to `out_cut`.
- If `s == t` (with `n > 0`), set `out_cut[s] = 1`, all other entries of `out_cut[0..n)` to `0`, and return `0`.
- Otherwise, return the maximum `s`-`t` flow and populate `out_cut[0..n)` with `{0, 1}` such that:
  - `out_cut[s] == 1` and `out_cut[t] == 0`,
  - the sum of `cap[e]` over all edges with `cap[e] > 0`, `out_cut[u[e]] == 1`, and `out_cut[v[e]] == 0` equals the returned flow.
  (Any valid minimum `s`-`t` cut is accepted; the reference returns vertices reachable from `s` in the residual network.)

## Rules

- Edit only `cand.cpp`. Keep all code inside `namespace TASK_NS`.
- Single-threaded, no filesystem/process/syscalls, no references to `ref::`.
- Verify locally with `./dev_check.sh` (supports optional `--march-native`).
