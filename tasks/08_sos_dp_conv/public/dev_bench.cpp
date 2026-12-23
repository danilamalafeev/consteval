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

struct DevRng {
    uint64_t s;
    explicit DevRng(uint64_t seed) : s(seed) {}
    uint64_t next() {
        uint64_t z = (s += 0x9e3779b97f4a7c15ULL);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        return z ^ (z >> 31);
    }
    int64_t range(int64_t lo, int64_t hi) {
        uint64_t span = static_cast<uint64_t>(hi) - static_cast<uint64_t>(lo) + 1ULL;
        return lo + static_cast<int64_t>(next() % span);
    }
};

template <class T>
inline void do_not_optimize(T const& val) {
    asm volatile("" : : "r,m"(val) : "memory");
}

static double median_ms(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    size_t k = v.size();
    return (k % 2) ? v[k / 2] : 0.5 * (v[k / 2 - 1] + v[k / 2]);
}

struct Case {
    uint32_t bits;
    std::vector<int64_t> a, b;
};

static Case make_case(uint32_t bits, uint64_t seed, int64_t lim) {
    Case c;
    c.bits = bits;
    size_t n = size_t{1} << bits;
    c.a.resize(n);
    c.b.resize(n);
    DevRng rng(seed);
    for (size_t i = 0; i < n; ++i) {
        c.a[i] = rng.range(-lim, lim);
        c.b[i] = rng.range(-lim, lim);
    }
    return c;
}

}  // namespace

int main() {
    std::vector<Case> cases;
    cases.push_back(make_case(17, 0xA017ULL, 4000));
    cases.push_back(make_case(18, 0xA018ULL, 2000));

    size_t max_n = size_t{1} << 18;
    std::vector<int64_t> ror(max_n), rand_(max_n), cor(max_n), cand_(max_n);
    for (const auto& c : cases) {
        size_t n = size_t{1} << c.bits;
        ref::solve_sos_or_and_conv(c.bits, c.a.data(), c.b.data(), ror.data(), rand_.data());
        cand::solve_sos_or_and_conv(c.bits, c.a.data(), c.b.data(), cor.data(), cand_.data());
        for (size_t i = 0; i < n; ++i) {
            if (ror[i] != cor[i] || rand_[i] != cand_[i]) {
                std::fprintf(stderr, "dev_bench FAIL mismatch bits=%u idx=%zu\n", c.bits, i);
                return 1;
            }
        }
    }

    auto bench_fn = [&](auto fn) -> double {
        std::vector<double> samples;
        for (int it = 0; it < 5; ++it) {
            auto t0 = std::chrono::steady_clock::now();
            int64_t acc = 0;
            for (const auto& c : cases) {
                fn(c.bits, c.a.data(), c.b.data(), cor.data(), cand_.data());
                acc ^= cor[0] ^ cand_[(size_t{1} << c.bits) - 1];
            }
            do_not_optimize(acc);
            auto t1 = std::chrono::steady_clock::now();
            samples.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
        }
        return median_ms(samples);
    };

    double ref_ms = bench_fn(ref::solve_sos_or_and_conv);
    double cand_ms = bench_fn(cand::solve_sos_or_and_conv);
    std::printf("dev_bench: ref_ms=%.3f cand_ms=%.3f speedup=%.3fx\n",
                ref_ms, cand_ms, ref_ms / (cand_ms > 1e-6 ? cand_ms : 1e-6));
    return 0;
}
