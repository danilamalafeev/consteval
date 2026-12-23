#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

#define TASK_NS ref
#include "interface.hpp"
#undef TASK_NS

#define TASK_NS cand
#include "interface.hpp"
#undef TASK_NS

namespace {

uint64_t rng_state = 0x123456789abcdef0ULL;
uint64_t next_u64() {
    uint64_t z = (rng_state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}
int64_t range_i64(int64_t lo, int64_t hi) {
    return lo + static_cast<int64_t>(next_u64() % static_cast<uint64_t>(hi - lo + 1));
}

void run_case(const char* name, size_t n, const std::vector<int32_t>& u,
              const std::vector<int32_t>& v, const std::vector<int64_t>& init_vals,
              int q_count) {
    const int32_t* up = n > 1 ? u.data() : nullptr;
    const int32_t* vp = n > 1 ? v.data() : nullptr;
    const int64_t* ip = n > 0 ? init_vals.data() : nullptr;
    auto* rctx = ref::create(n, up, vp, ip);
    auto* cctx = cand::create(n, up, vp, ip);
    if (n > 0) {
        for (int i = 0; i < q_count; ++i) {
            uint32_t op = static_cast<uint32_t>(next_u64() & 3ULL);
            int32_t a = static_cast<int32_t>(range_i64(0, static_cast<int64_t>(n) - 1));
            int32_t b = static_cast<int32_t>(range_i64(0, static_cast<int64_t>(n) - 1));
            int64_t val = (op <= 1) ? range_i64(-100000, 100000) : 0;
            int64_t ra = ref::apply_op(rctx, op, a, b, val);
            int64_t ca = cand::apply_op(cctx, op, a, b, val);
            if (ra != ca) {
                std::fprintf(stderr, "FAIL %s q=%d op=%u u=%d v=%d ref=%lld cand=%lld\n",
                             name, i, op, a, b, static_cast<long long>(ra),
                             static_cast<long long>(ca));
                std::exit(1);
            }
        }
    }
    ref::destroy(rctx);
    cand::destroy(cctx);
}

}  // namespace

int main() {
    run_case("empty", 0, {}, {}, {}, 0);
    run_case("single", 1, {}, {}, {42}, 30);

    for (int tc = 0; tc < 12; ++tc) {
        size_t n = static_cast<size_t>(2 + tc * 7);
        std::vector<int32_t> u(n - 1), v(n - 1);
        std::vector<int64_t> init(n);
        for (size_t i = 0; i < n; ++i) init[i] = range_i64(-1000, 1000);
        for (size_t i = 1; i < n; ++i) {
            u[i - 1] = static_cast<int32_t>(i);
            v[i - 1] = static_cast<int32_t>(tc % 3 == 0 ? i - 1 : range_i64(0, static_cast<int64_t>(i) - 1));
        }
        run_case("dev_tree", n, u, v, init, 200);
    }
    std::printf("dev_verify OK\n");
    return 0;
}
