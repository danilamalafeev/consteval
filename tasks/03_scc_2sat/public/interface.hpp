#include <cstddef>
#include <cstdint>

#ifndef TASK_NS
#define TASK_NS cand
#endif

namespace TASK_NS {

bool solve_2sat(size_t num_vars,
                size_t num_clauses,
                const int32_t* x,
                const uint8_t* ex,
                const int32_t* y,
                const uint8_t* ey,
                uint8_t* out_ans);

}  // namespace TASK_NS
