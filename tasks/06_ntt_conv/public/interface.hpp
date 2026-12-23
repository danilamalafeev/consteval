#include <cstddef>
#include <cstdint>

#ifndef TASK_NS
#define TASK_NS cand
#endif

namespace TASK_NS {

void ntt_convolve(const int64_t* a, size_t n, const int64_t* b, size_t m, int64_t* out);

}  // namespace TASK_NS
