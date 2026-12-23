#include <algorithm>
#include <chrono>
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

uint64_t rng_state = 0xfeedfacecafebeefULL;
uint64_t next_u64() {
    uint64_t z = (rng_state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

struct Query { uint32_t op; int32_t u, v; int64_t val; };

double median_ms(std::vector<double> xs) {
    std::sort(xs.begin(), xs.end());
    return xs[xs.size() / 2];
}

template <class CreateFn, class ApplyFn, class DestroyFn>
double bench_queries(size_t n, const std::vector<int32_t>& u, const std::vector<int32_t>& v,
                     const std::vector<int64_t>& init, const std::vector<Query>& qs,
                     CreateFn cr, ApplyFn ap, DestroyFn ds, int64_t& out_chk) {
    std::vector<double> times;
    int64_t chk = 0;
    for (int r = 0; r < 5; ++r) {
        auto* ctx = cr(n, u.data(), v.data(), init.data());
        int64_t last = 0;
        auto t0 = std::chrono::steady_clock::now();
        for (const auto& q : qs) {
            int32_t a = static_cast<int32_t>((static_cast<uint64_t>(q.u) + static_cast<uint64_t>(last)) % n);
            int32_t b = static_cast<int32_t>((static_cast<uint64_t>(q.v) + static_cast<uint64_t>(last >> 1)) % n);
            int64_t ans = ap(ctx, q.op, a, b, q.val);
            if (q.op >= 2) last = ans;
            chk ^= static_cast<int64_t>(ans * 1315423911ULL);
        }
        auto t1 = std::chrono::steady_clock::now();
        ds(ctx);
        times.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
    }
    out_chk = chk;
    return median_ms(times);
}

}  // namespace

int main() {
    constexpr size_t N = 20000;
    constexpr size_t Q = 60000;
    std::vector<int32_t> u(N - 1), v(N - 1);
    std::vector<int64_t> init(N);
    for (size_t i = 0; i < N; ++i) init[i] = static_cast<int64_t>(next_u64() % 1000) - 500;
    for (size_t i = 1; i < N; ++i) {
        u[i - 1] = static_cast<int32_t>(i);
        v[i - 1] = static_cast<int32_t>(next_u64() % i);
    }
    std::vector<Query> qs(Q);
    for (size_t i = 0; i < Q; ++i) {
        qs[i] = {static_cast<uint32_t>(next_u64() & 3ULL),
                 static_cast<int32_t>(next_u64() % N),
                 static_cast<int32_t>(next_u64() % N),
                 static_cast<int64_t>(next_u64() % 201) - 100};
    }
    int64_t rc = 0, cc = 0;
    double rm = bench_queries(N, u, v, init, qs, ref::create, ref::apply_op, ref::destroy, rc);
    double cm = bench_queries(N, u, v, init, qs, cand::create, cand::apply_op, cand::destroy, cc);
    std::printf("ref_ms=%.3f cand_ms=%.3f speedup=%.3fx checksum_ok=%d\n", rm, cm, rm / cm, rc == cc);
    return rc == cc ? 0 : 1;
}
