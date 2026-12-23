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

struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed) : s(seed) {}
    uint64_t next() {
        uint64_t z = (s += 0x9e3779b97f4a7c15ULL);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        return z ^ (z >> 31);
    }
};

struct RawOp {
    uint32_t op;
    uint32_t a, b;
    uint64_t x;
};

double median(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

template <typename CreateFn, typename ApplyFn, typename DestroyFn>
void bench_impl(CreateFn create_fn, ApplyFn apply_fn, DestroyFn destroy_fn,
                const std::vector<int64_t>& init, const std::vector<RawOp>& ops,
                double& build_ms, double& query_ms, uint64_t& checksum) {
    const int32_t n = static_cast<int32_t>(init.size());
    std::vector<double> b_samples, q_samples;
    uint64_t last_hash = 0;

    for (int it = 0; it < 5; ++it) {
        auto tb0 = std::chrono::steady_clock::now();
        auto* ctx = create_fn(init.data(), init.size());
        destroy_fn(ctx);
        auto tb1 = std::chrono::steady_clock::now();
        b_samples.push_back(std::chrono::duration<double, std::milli>(tb1 - tb0).count());
    }

    for (int it = 0; it < 5; ++it) {
        auto* ctx = create_fn(init.data(), init.size());
        int64_t last_ans = 0;
        uint64_t h = 0x243f6a8885a308d3ULL;
        auto tq0 = std::chrono::steady_clock::now();
        for (const auto& q : ops) {
            int32_t l = static_cast<int32_t>((q.a ^ static_cast<uint64_t>(last_ans)) % static_cast<uint64_t>(n));
            int32_t r = static_cast<int32_t>((q.b ^ (static_cast<uint64_t>(last_ans) >> 1)) % static_cast<uint64_t>(n));
            if (l > r) { int32_t t = l; l = r; r = t; }
            int64_t x = 0;
            if (q.op == 0) x = static_cast<int64_t>((q.x + static_cast<uint64_t>(last_ans)) % 1000ULL);
            else if (q.op == 1) x = static_cast<int64_t>((q.x + static_cast<uint64_t>(last_ans)) % 200ULL);
            else if (q.op == 3) {
                int64_t tot = apply_fn(ctx, 2, 0, n - 1, 0);
                x = tot > 0 ? static_cast<int64_t>((q.x ^ static_cast<uint64_t>(last_ans)) % static_cast<uint64_t>(tot + 1)) : 0;
            }
            int64_t res = apply_fn(ctx, q.op, l, r, x);
            last_ans = res;
            h = (h ^ static_cast<uint64_t>(res)) * 0x9e3779b97f4a7c15ULL;
        }
        auto tq1 = std::chrono::steady_clock::now();
        asm volatile("" : : "r,m"(h) : "memory");
        destroy_fn(ctx);
        q_samples.push_back(std::chrono::duration<double, std::milli>(tq1 - tq0).count());
        last_hash = h;
    }
    build_ms = median(std::move(b_samples));
    query_ms = median(std::move(q_samples));
    checksum = last_hash;
}

}  // namespace

int main() {
    const size_t n = 100000;
    const size_t q = 80000;
    Rng rng(0xDEADBEEF04ULL);
    std::vector<int64_t> init(n);
    for (size_t i = 0; i < n; ++i) init[i] = static_cast<int64_t>(rng.next() % 100ULL);
    std::vector<RawOp> ops(q);
    for (size_t i = 0; i < q; ++i) {
        ops[i] = RawOp{static_cast<uint32_t>(rng.next() % 4ULL),
                       static_cast<uint32_t>(rng.next()),
                       static_cast<uint32_t>(rng.next()),
                       rng.next()};
    }
    double rb = 0, rq = 0, cb = 0, cq = 0;
    uint64_t rh = 0, ch = 0;
    bench_impl(ref::create, ref::apply_op, ref::destroy, init, ops, rb, rq, rh);
    bench_impl(cand::create, cand::apply_op, cand::destroy, init, ops, cb, cq, ch);
    if (rh != ch) {
        std::fprintf(stderr, "[FAIL] dev_bench checksum mismatch\n");
        return 1;
    }
    double rt = rb + rq, ct = cb + cq;
    std::printf("build ref=%.3fms cand=%.3fms | query ref=%.3fms cand=%.3fms | total ref=%.3fms cand=%.3fms speedup=%.2fx\n",
                rb, cb, rq, cq, rt, ct, rt / std::max(ct, 1e-6));
    return 0;
}
