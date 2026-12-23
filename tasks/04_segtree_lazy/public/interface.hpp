#include <cstddef>
#include <cstdint>

#ifndef TASK_NS
#define TASK_NS cand
#endif

namespace TASK_NS {

struct Context;

Context* create(const int64_t* a, size_t n);
int64_t apply_op(Context* ctx, uint32_t op, int32_t l, int32_t r, int64_t x);
void destroy(Context* ctx);

}  // namespace TASK_NS
