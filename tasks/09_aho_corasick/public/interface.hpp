#include <cstddef>
#include <cstdint>

#ifndef TASK_NS
#define TASK_NS cand
#endif

namespace TASK_NS {

struct Context;

Context* create(const char* pat_blob, const uint32_t* offsets,
                const uint32_t* lengths, size_t num_pats);
int64_t count_matches(const Context* ctx, const char* text, size_t len);
void destroy(Context* ctx);

}  // namespace TASK_NS
