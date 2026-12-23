# 03_scc_2sat

## Problem

Solve a 2-SAT instance on `num_vars` boolean variables (`0 .. num_vars - 1`) and `num_clauses` disjunctions.

Each clause `i` (`0 <= i < num_clauses`) is:

```
(ans[x[i]] == ex[i]) || (ans[y[i]] == ey[i])
```

where `0 <= x[i], y[i] < num_vars` and `ex[i], ey[i] in {0, 1}`.

## Interface

Defined in `interface.hpp` inside `namespace TASK_NS` (defaults to `cand`):

```cpp
bool solve_2sat(size_t num_vars,
                size_t num_clauses,
                const int32_t* x,
                const uint8_t* ex,
                const int32_t* y,
                const uint8_t* ey,
                uint8_t* out_ans);
```

## Contract

- If `num_vars == 0`, return `true` (do not dereference `out_ans` if `num_vars == 0`).
- If `num_clauses == 0`, `x/ex/y/ey` may be `nullptr` (or zero-length); do not dereference them.
- If the formula is satisfiable: return `true` and fill `out_ans[0 .. num_vars - 1]` with values in `{0, 1}` satisfying every clause. Any valid satisfying assignment is accepted.
- If the formula is unsatisfiable: return `false`. (`out_ans` contents are ignored.)
- Inputs are read-only; do not allocate excessive memory or use threads/IO/syscalls.

## Evaluation

Run `bash public/dev_check.sh` for local ASan/UBSan verification and `-O3` benchmarking.
The hidden harness tests small exhaustive formulas, edge cases, random stress tests, exact-size ASan bounds, and latency/throughput across multiple graph profiles.
