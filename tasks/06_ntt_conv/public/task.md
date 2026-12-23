# Task 06: Polynomial Convolution Modulo 998244353 (NTT)

Compute the exact polynomial convolution modulo `998244353` (primitive root `3`).

## Interface

See `interface.hpp`:

```cpp
void ntt_convolve(const int64_t* a, size_t n, const int64_t* b, size_t m, int64_t* out);
```

- When `n == 0 || m == 0`, return immediately without writing to `out` (or dereferencing `a`/`b`).
- Otherwise `out` must contain `n + m - 1` coefficients where:
  `out[k] = (sum_{i + j = k} a[i] * b[j]) mod 998244353`, normalized to `[0, 998244352]`.
- Input coefficients `a[i]` and `b[j]` may be negative and may exceed `998244353` in magnitude (including `INT32_MIN`, `INT32_MAX`, and values up to `±1e15`).
- Inputs `a` and `b` must not be modified. `out` does not alias `a` or `b`.

## Evaluation

- `ref.cpp` uses a classic recursive-free 64-bit iterative Cooley-Tukey NTT (`int64_t` modulo `%`).
- Verification covers exhaustive small inputs, boundary/power-of-two±1 lengths, extreme coefficient values, stress tests, and ASan/UBSan exact-sized buffer checks.
- Benchmark runs across multiple convolution profiles and reports median total time (`ref_ms` vs `cand_ms`).
