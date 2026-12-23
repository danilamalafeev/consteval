#include <cstddef>
#include <cstdint>

#ifndef TASK_NS
#define TASK_NS cand
#endif

namespace TASK_NS {

void solve_dijkstra_multi(size_t n, size_t m, const int32_t* u,
                          const int32_t* v, const int64_t* w,
                          const int32_t* sources, size_t k, int64_t* out_dist);

}  // namespace TASK_NS
