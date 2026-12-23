# Task 07: Gaussian Elimination over $\mathbb{F}_2$ (`solve_gauss_f2`)

## Problem Statement
Given a binary matrix $A \in \mathbb{F}_2^{n \times m}$ and a binary right-hand side vector $b \in \mathbb{F}_2^n$, determine whether the linear system $A x = b \pmod 2$ is consistent.
If consistent, compute $\operatorname{rank}(A)$ and return any valid solution vector $x \in \mathbb{F}_2^m$; otherwise return `-1`.

## Signature
```cpp
int32_t solve_gauss_f2(size_t n, size_t m,
                       const uint64_t* a_bits, size_t row_words,
                       const uint8_t* b, uint64_t* out_x_bits);
```

## Input / Output Contract
- Constraints: `0 <= n <= 2048`, `0 <= m <= 2048`, `row_words == (m + 63) / 64`.
- Row `i` of $A$ is stored in `a_bits[i * row_words .. i * row_words + row_words - 1]`.
- Bit `j` (`0 <= j < m`) of row `i` is `(a_bits[i * row_words + (j >> 6)] >> (j & 63)) & 1`.
- Any trailing bits at index `>= m` in `a_bits` must be ignored.
- Right-hand side bit `i` is `b[i] & 1` (higher bits in `b[i]` must be ignored).
- If `n == 0`: zero `out_x_bits[0..row_words-1]` (when `row_words > 0`) and return `0`.
- If `m == 0`: return `-1` if there exists `i in [0, n)` with `(b[i] & 1) != 0`; otherwise return `0`.
- If consistent (`rank >= 0`):
  - Return `rank == rank_F2(A)`.
  - Write `x` to `out_x_bits[0..row_words-1]`.
  - Every trailing bit at index `>= m` in the last word of `out_x_bits` MUST be `0`.
  - For every row `i in [0, n)`: `popcount(A[i] & x) % 2 == (b[i] & 1)`.
- If inconsistent: return `-1` (`out_x_bits` may be left unspecified).
- `solve_gauss_f2` may be called repeatedly with different inputs reusing the same output buffer; no hidden cross-call state is allowed.

## Verification
- Correctness is checked with `check_valid` (exact rank match, trailing bits strictly zero, and $A x \equiv b \pmod 2$ for every row) — any valid solution vector $x$ is accepted.
- Runs under ASan + UBSan with exact-sized heap allocations.
- Single-threaded, standard C++20, no I/O or forbidden headers/symbols.
