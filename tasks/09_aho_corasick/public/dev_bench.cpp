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

struct PatSet {
    std::vector<char> blob;
    std::vector<uint32_t> off, len;
    void add(const std::string& p) {
        off.push_back(static_cast<uint32_t>(blob.size()));
        len.push_back(static_cast<uint32_t>(p.size()));
        blob.insert(blob.end(), p.begin(), p.end());
    }
};

PatSet make_pats(SplitMix64& rng, int count, int min_l, int max_l, int alpha) {
    PatSet ps;
    for (int i = 0; i < count; ++i) {
        int L = min_l + static_cast<int>(rng.bounded(max_l - min_l + 1));
        std::string s(L, 'a');
        for (char& ch : s) ch = static_cast<char>('a' + rng.bounded(alpha));
        ps.add(s);
    }
    return ps;
}

std::string make_text(SplitMix64& rng, size_t n, int alpha) {
    std::string s(n, 'a');
    for (char& ch : s) ch = static_cast<char>('a' + rng.bounded(alpha));
    return s;
}

template <class Ctx, class CreateFn, class CountFn, class DestroyFn>
void bench_impl(const PatSet& ps, const std::vector<std::string>& texts,
                CreateFn create_fn, CountFn count_fn, DestroyFn destroy_fn,
                double& build_ms, double& query_ms, int64_t& sum_out) {
    std::vector<double> b_samples, q_samples;
    for (int it = 0; it < 5; ++it) {
        auto t0 = std::chrono::steady_clock::now();
        Ctx* ctx = create_fn(ps.blob.data(), ps.off.data(), ps.len.data(),
                             ps.len.size());
        do_not_optimize(ctx);
        destroy_fn(ctx);
        auto t1 = std::chrono::steady_clock::now();
        b_samples.push_back(elapsed_ms(t0, t1));
    }
    Ctx* ctx = create_fn(ps.blob.data(), ps.off.data(), ps.len.data(),
                         ps.len.size());
    sum_out = 0;
    for (int it = 0; it < 7; ++it) {
        int64_t acc = 0;
        auto t0 = std::chrono::steady_clock::now();
        for (const auto& t : texts) {
            acc += count_fn(ctx, t.data(), t.size());
        }
        auto t1 = std::chrono::steady_clock::now();
        do_not_optimize(acc);
        sum_out = acc;
        q_samples.push_back(elapsed_ms(t0, t1));
    }
    destroy_fn(ctx);
    build_ms = median(std::move(b_samples));
    query_ms = median(std::move(q_samples));
}

}  // namespace

int main() {
    SplitMix64 rng(0xDEADBEEF11223344ULL);
    PatSet ps = make_pats(rng, 4000, 4, 14, 6);
    std::vector<std::string> texts;
    for (int i = 0; i < 4; ++i) texts.push_back(make_text(rng, 1000000, 6));

    double rb = 0, rq = 0, cb = 0, cq = 0;
    int64_t rsum = 0, csum = 0;
    bench_impl<ref::Context>(ps, texts, ref::create, ref::count_matches,
                             ref::destroy, rb, rq, rsum);
    bench_impl<cand::Context>(ps, texts, cand::create, cand::count_matches,
                              cand::destroy, cb, cq, csum);
    if (rsum != csum) {
        std::fprintf(stderr, "CHECKSUM MISMATCH: ref=%lld cand=%lld\n",
                     (long long)rsum, (long long)csum);
        return 1;
    }
    double rtot = rb + rq, ctot = cb + cq;
    std::printf(
        "dev_bench: ref=%.3fms (build=%.3f query=%.3f) "
        "cand=%.3fms (build=%.3f query=%.3f) speedup=%.3fx\n",
        rtot, rb, rq, ctot, cb, cq, rtot / std::max(ctot, 1e-6));
    return 0;
}
