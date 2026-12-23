#include <cstddef>
#include <cstdint>

#ifndef TASK_NS
#define TASK_NS cand
#endif

namespace TASK_NS {

// Computes exact bitwise OR and AND convolutions over N = 1ULL << bits elements (bits <= 21):
//   out_or[m]  = sum_{i | j == m} a[i] * b[j]
//   out_and[m] = sum_{i & j == m} a[i] * b[j]
// Inputs are guaranteed so that all intermediate SOS sums and products fit in int64_t.
// Buffers a, b, out_or, out_and each have length N = 1ULL << bits (out_or and out_and distinct).
void solve_sos_or_and_conv(uint32_t bits, const int64_t* a, const int64_t* b,
                           int64_t* out_or, int64_t* out_and);

}  // namespace TASK_NS
