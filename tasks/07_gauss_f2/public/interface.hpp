#include <cstddef>
#include <cstdint>

#ifndef TASK_NS
#define TASK_NS cand
#endif

namespace TASK_NS {

// Solves A * x = b over F2, where A is n x m stored row-major in uint64_t words.
// row_words == (m + 63) / 64. Bit j of row i is (a_bits[i * row_words + (j >> 6)] >> (j & 63)) & 1.
// Right-hand side bit i is (b[i] & 1).
// Returns rank(A) (>= 0) and writes a solution to out_x_bits[0..row_words-1]
// with all trailing bits >= m strictly cleared to 0, or returns -1 if inconsistent.
// Special cases:
//   - n == 0: zeroes out_x_bits[0..row_words-1] (if row_words > 0) and returns 0.
//   - m == 0: returns -1 if any (b[i] & 1) != 0, otherwise returns 0.
int32_t solve_gauss_f2(size_t n, size_t m, const uint64_t* a_bits, size_t row_words,
                       const uint8_t* b, uint64_t* out_x_bits);

}  // namespace TASK_NS
