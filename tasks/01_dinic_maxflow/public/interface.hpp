#include <cstddef>
#include <cstdint>

#ifndef TASK_NS
#define TASK_NS cand
#endif

namespace TASK_NS {

int64_t solve_maxflow_mincut(size_t n, size_t m, int32_t s, int32_t t,
                             const int32_t* u, const int32_t* v,
                             const int64_t* cap, uint8_t* out_cut);

}  // namespace TASK_NS
