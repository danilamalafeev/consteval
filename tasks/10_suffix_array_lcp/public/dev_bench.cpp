#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#define TASK_NS ref
#include "interface.hpp"
#undef TASK_NS

#define TASK_NS cand
#include "interface.hpp"
#undef TASK_NS

namespace {

struct SplitMix64 {
    uint64_t s;
    explicit SplitMix64(uint64_t seed) : s(seed) {}
    uint64_t next() {
        uint64_t z = (s += 0x9e3779b97f4a7c15ULL);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        return z ^ (z >> 31);
    }
    uint64_t bounded(uint64_t n) { return n ? (next() % n) : 0; }
};

template <class T>
inline void do_not_optimize(const T& v) {
    asm volatile("" : : "r,m"(v) : "memory");
}

double median(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    size_t m = v.size() / 2;
    return (v.size() % 2) ? v[m] : 0.5 * (v[m - 1] + v[m]);
}

double elapsed_ms(std::chrono::steady_clock::time_point a,
                  std::chrono::steady_clock::time_point b) {
    return std::chrono::duration<double, std::milli>(b - a).count();
}

template <class Ctx, class CreateFn, class LcpFn, class CmpFn, class DestroyFn>
void bench_impl(const std::string& s, const std::vector<uint32_t>& seeds,
                CreateFn create_fn, LcpFn lcp_fn, CmpFn cmp_fn,
                DestroyFn destroy_fn, double& build_ms, double& query_ms,
                uint64_t& out_hash) {
    size_t n = s.size();
    int32_t ni = static_cast<int32_t>(n);
    std::vector<int32_t> sa(n), lcp(n);
    std::vector<double> b_ms, q_ms;
    for (int it = 0; it < 5; ++it) {
        auto t0 = std::chrono::steady_clock::now();
        Ctx* ctx = create_fn(s.data(), n, sa.data(), lcp.data());
        do_not_optimize(sa.data());
        destroy_fn(ctx);
        auto t1 = std::chrono::steady_clock::now();
        b_ms.push_back(elapsed_ms(t0, t1));
    }
    Ctx* ctx = create_fn(s.data(), n, sa.data(), lcp.data());
    uint64_t h = 0;
    for (size_t i = 0; i < n; ++i) {
        h = h * 1315423911ULL + static_cast<uint32_t>(sa[i]) * 17ULL +
            static_cast<uint32_t>(lcp[i]);
    }
    for (int it = 0; it < 7; ++it) {
        int32_t last = 1;
        uint64_t acc = h;
        auto t0 = std::chrono::steady_clock::now();
        for (size_t q = 0; q + 3 < seeds.size(); q += 4) {
            int32_t i = static_cast<int32_t>((seeds[q] ^ static_cast<uint32_t>(last)) % ni);
            int32_t j = static_cast<int32_t>((seeds[q + 1] + static_cast<uint32_t>(last)) % ni);
            int32_t r = lcp_fn(ctx, i, j);
            int32_t l1 = static_cast<int32_t>((seeds[q + 2] ^ static_cast<uint32_t>(r)) % ni);
            int32_t len1 = 1 + static_cast<int32_t>((seeds[q + 3] % 64) % (ni - l1));
            int32_t l2 = static_cast<int32_t>((i + r) % ni);
            int32_t len2 = 1 + static_cast<int32_t>(((seeds[q] >> 5) % 64) % (ni - l2));
            int32_t c = cmp_fn(ctx, l1, l1 + len1 - 1, l2, l2 + len2 - 1);
            last = r + c + 3;
            acc = acc * 0x9e3779b97f4a7c15ULL + static_cast<uint64_t>(last);
        }
        auto t1 = std::chrono::steady_clock::now();
        do_not_optimize(acc);
        if (it == 0) out_hash = acc;
        q_ms.push_back(elapsed_ms(t0, t1));
    }
    destroy_fn(ctx);
    build_ms = median(std::move(b_ms));
    query_ms = median(std::move(q_ms));
}

}  // namespace

int main() {
    SplitMix64 rng(0x5A105A10DEADBEEFULL);
    const size_t n = 120000;
    std::string s(n, 'a');
    for (char& ch : s) ch = static_cast<char>('a' + rng.bounded(3));
    std::vector<uint32_t> seeds(4 * 250000);
    for (auto& x : seeds) x = static_cast<uint32_t>(rng.next());

    double rb = 0, rq = 0, cb = 0, cq = 0;
    uint64_t rh = 0, ch = 0;
    bench_impl<ref::Context>(s, seeds, ref::create, ref::query_lcp,
                             ref::compare_substrings, ref::destroy, rb, rq, rh);
    bench_impl<cand::Context>(s, seeds, cand::create, cand::query_lcp,
                              cand::compare_substrings, cand::destroy, cb, cq, ch);
    if (rh != ch) {
        std::fprintf(stderr, "CHECKSUM MISMATCH\n");
        return 1;
    }
    double rtot = rb + rq, ctot = cb + cq;
    std::printf(
        "dev_bench: ref=%.3fms (build=%.3f query=%.3f) "
        "cand=%.3fms (build=%.3f query=%.3f) speedup=%.3fx\n",
        rtot, rb, rq, ctot, cb, cq, rtot / std::max(ctot, 1e-6));
    return 0;
}
