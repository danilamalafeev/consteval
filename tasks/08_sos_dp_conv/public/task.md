# Task 08: Bitwise OR & AND Convolution via SOS DP (`solve_sos_or_and_conv`)

## Problem Statement
Given two integer arrays $a, b$ of length $N = 2^{\text{bits}}$ ($0 \le \text{bits} \le 21$), compute both:
- Exact bitwise OR convolution:
  $$\text{out\_or}[m] = \sum_{i \mid j = m} a[i] \cdot b[j]$$
- Exact bitwise AND convolution:
  $$\text{out\_and}[m] = \sum_{i \mathbin{\&} j = m} a[i] \cdot b[j]$$

## Signature
```cpp
void solve_sos_or_and_conv(uint32_t bits, const int64_t* a, const int64_t* b,
                           int64_t* out_or, int64_t* out_and);
```

## Input / Output Contract
- Constraints: `0 <= bits <= 21`, `N = 1ULL << bits`.
- Input arrays `a` and `b` are read-only and have length `N`.
- Output arrays `out_or` and `out_and` are distinct writable buffers of length `N`.
- All input values satisfy bounds such that $\left(\sum |a[i]|\right)\left(\sum |b[i]|\right)$ fits in signed `int64_t` (so all forward SOS sums, pointwise products, inverse Mobius steps, and final outputs are exact with zero overflow).
- `solve_sos_or_and_conv` must produce exact bit-for-bit results equal to the mathematical sums for every `m in [0, N)`.
- Handle `bits == 0` (`N == 1`, `out_or[0] = out_and[0] = a[0] * b[0]`) cleanly.
- May be called repeatedly with different inputs reusing the same output buffers; no hidden cross-call state is allowed.

## Verification
- Exact element-wise comparison against the reference on both `out_or` and `out_and`.
- Runs under ASan + UBSan with exact-sized heap allocations.
- Single-threaded, standard C++20, no I/O or forbidden headers/symbols.
