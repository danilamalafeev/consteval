#include <algorithm>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#define TASK_NS ref
#include "interface.hpp"
#undef TASK_NS
#define TASK_NS cand
#include "interface.hpp"
#undef TASK_NS

namespace {

struct DevRng {
    uint64_t s;
    explicit DevRng(uint64_t seed) : s(seed) {}
    uint64_t next() {
        uint64_t z = (s += 0x9e3779b97f4a7c15ULL);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        return z ^ (z >> 31);
    }
};

template <class T>
inline void do_not_optimize(T const& val) {
    asm volatile("" : : "r,m"(val) : "memory");
}

static uint64_t tail_mask(size_t m) {
    size_t rem = m & 63;
    return rem == 0 ? ~0ULL : ((1ULL << rem) - 1ULL);
}

static bool check_valid(size_t n, size_t m, const uint64_t* a, size_t rw,
                        const uint8_t* b, int32_t rr, int32_t cr, const uint64_t* x) {
    if (cr != rr) return false;
    if (cr < 0 || m == 0) return true;
    uint64_t mask = tail_mask(m);
    if ((x[rw - 1] & ~mask) != 0) return false;
    for (size_t i = 0; i < n; ++i) {
        unsigned p = 0;
        const uint64_t* row = a + i * rw;
        for (size_t w = 0; w + 1 < rw; ++w) p ^= std::popcount(row[w] & x[w]) & 1;
        p ^= std::popcount((row[rw - 1] & mask) & x[rw - 1]) & 1;
        if (p != (b[i] & 1u)) return false;
    }
    return true;
}

static double median_ms(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    size_t k = v.size();
    return (k % 2) ? v[k / 2] : 0.5 * (v[k / 2 - 1] + v[k / 2]);
}

struct Case {
    size_t n, m, rw;
    std::vector<uint64_t> a;
    std::vector<uint8_t> b;
    int32_t ref_rank = 0;
};

static Case make_case(size_t n, size_t m, uint64_t seed) {
    Case c;
    c.n = n;
    c.m = m;
    c.rw = (m + 63) / 64;
    c.a.assign(n * c.rw, 0);
    c.b.assign(n, 0);
    DevRng rng(seed);
    uint64_t mask = tail_mask(m);
    std::vector<uint64_t> xt(c.rw, 0);
    for (size_t w = 0; w < c.rw; ++w) xt[w] = rng.next();
    if (c.rw > 0) xt[c.rw - 1] &= mask;
    for (size_t i = 0; i < n; ++i) {
        unsigned p = 0;
        for (size_t w = 0; w < c.rw; ++w) {
            c.a[i * c.rw + w] = rng.next();
            uint64_t aw = (w + 1 == c.rw) ? (c.a[i * c.rw + w] & mask) : c.a[i * c.rw + w];
            p ^= std::popcount(aw & xt[w]) & 1;
        }
        c.b[i] = static_cast<uint8_t>(p);
    }
    return c;
}

}  // namespace

int main() {
    std::vector<Case> cases;
    cases.push_back(make_case(1024, 1024, 0x111111ULL));
    cases.push_back(make_case(1280, 1280, 0x222222ULL));

    size_t max_rw = 0;
    for (const auto& c : cases) max_rw = std::max(max_rw, c.rw);
    std::vector<uint64_t> out(max_rw, 0);

    for (auto& c : cases) {
        c.ref_rank = ref::solve_gauss_f2(c.n, c.m, c.a.data(), c.rw, c.b.data(), out.data());
        int32_t cr = cand::solve_gauss_f2(c.n, c.m, c.a.data(), c.rw, c.b.data(), out.data());
        if (!check_valid(c.n, c.m, c.a.data(), c.rw, c.b.data(), c.ref_rank, cr, out.data())) {
            std::fprintf(stderr, "dev_bench FAIL validation (%zux%zu)\n", c.n, c.m);
            return 1;
        }
    }

    auto bench_fn = [&](auto fn) -> double {
        std::vector<double> samples;
        for (int it = 0; it < 5; ++it) {
            auto t0 = std::chrono::steady_clock::now();
            int64_t acc = 0;
            for (const auto& c : cases) {
                int32_t r = fn(c.n, c.m, c.a.data(), c.rw, c.b.data(), out.data());
                acc += r;
                if (c.rw > 0) do_not_optimize(out[0]);
            }
            do_not_optimize(acc);
            auto t1 = std::chrono::steady_clock::now();
            samples.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
        }
        return median_ms(samples);
    };

    double ref_ms = bench_fn(ref::solve_gauss_f2);
    double cand_ms = bench_fn(cand::solve_gauss_f2);
    std::printf("dev_bench: ref_ms=%.3f cand_ms=%.3f speedup=%.3fx\n",
                ref_ms, cand_ms, ref_ms / (cand_ms > 1e-6 ? cand_ms : 1e-6));
    return 0;
}
