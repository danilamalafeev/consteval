#include <cstddef>
#include <cstdint>

#ifndef TASK_NS
#define TASK_NS cand
#endif

namespace TASK_NS {

struct Context;

Context* create(size_t n, const int32_t* u, const int32_t* v, const int64_t* init_vals);
int64_t apply_op(Context* ctx, uint32_t op, int32_t u, int32_t v, int64_t val);
void destroy(Context* ctx);

}  // namespace TASK_NS
