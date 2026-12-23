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

uint64_t rng_state = 0x1122334455667788ULL;
uint64_t next_u64() {
    uint64_t z = (rng_state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

double median_ms(std::vector<double> xs) {
    std::sort(xs.begin(), xs.end());
    return xs[xs.size() / 2];
}

template <class Fn>
double bench_one(const std::vector<int64_t>& a, const std::vector<int64_t>& b,
                 std::vector<int64_t>& out, Fn fn) {
    fn(a.data(), a.size(), b.data(), b.size(), out.data());
    std::vector<double> samples;
    for (int r = 0; r < 5; ++r) {
        auto t0 = std::chrono::steady_clock::now();
        fn(a.data(), a.size(), b.data(), b.size(), out.data());
        auto t1 = std::chrono::steady_clock::now();
        samples.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
    }
    return median_ms(samples);
}

}  // namespace

int main() {
    constexpr size_t N = 1 << 16;
    constexpr size_t M = 1 << 16;
    std::vector<int64_t> a(N), b(M), rout(N + M - 1), cout(N + M - 1);
    for (auto& x : a) x = static_cast<int64_t>(next_u64() % 998244353ULL);
    for (auto& x : b) x = static_cast<int64_t>(next_u64() % 998244353ULL);
    double rm = bench_one(a, b, rout, ref::ntt_convolve);
    double cm = bench_one(a, b, cout, cand::ntt_convolve);
    bool ok = (rout == cout);
    std::printf("ref_ms=%.3f cand_ms=%.3f speedup=%.3fx checksum_ok=%d\n", rm, cm, rm / cm, ok);
    return ok ? 0 : 1;
}
