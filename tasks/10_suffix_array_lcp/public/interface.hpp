#include <cstddef>
#include <cstdint>

#ifndef TASK_NS
#define TASK_NS cand
#endif

namespace TASK_NS {

struct Context;

Context* create(const char* s, size_t n, int32_t* out_sa, int32_t* out_lcp);
int32_t query_lcp(const Context* ctx, int32_t i, int32_t j);
int32_t compare_substrings(const Context* ctx, int32_t l1, int32_t r1,
                           int32_t l2, int32_t r2);
void destroy(Context* ctx);

}  // namespace TASK_NS
