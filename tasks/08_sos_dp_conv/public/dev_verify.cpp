#include <cassert>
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
    int64_t range(int64_t lo, int64_t hi) {
        uint64_t span = static_cast<uint64_t>(hi) - static_cast<uint64_t>(lo) + 1ULL;
        return lo + static_cast<int64_t>(next() % span);
    }
};

static int64_t safe_bound(uint32_t bits) {
    // Ensure (N * M)^2 < 2^62 => N * M < 2^31
    uint64_t limit = (1ULL << 30) / (1ULL << bits);
    return static_cast<int64_t>(limit > 10000 ? 10000 : (limit > 0 ? limit : 1));
}

static void run_case(uint32_t bits, const std::vector<int64_t>& a,
                     const std::vector<int64_t>& b, const char* tag) {
    size_t n = size_t{1} << bits;
    std::vector<int64_t> ror(n, -1), rand_(n, -1), cor(n, -2), cand_(n, -2);
    ref::solve_sos_or_and_conv(bits, a.data(), b.data(), ror.data(), rand_.data());
    cand::solve_sos_or_and_conv(bits, a.data(), b.data(), cor.data(), cand_.data());
    for (size_t i = 0; i < n; ++i) {
        if (cor[i] != ror[i] || cand_[i] != rand_[i]) {
            std::fprintf(stderr, "FAIL [%s]: bits=%u idx=%zu or=(%lld vs %lld) and=(%lld vs %lld)\n",
                         tag, bits, i,
                         static_cast<long long>(ror[i]), static_cast<long long>(cor[i]),
                         static_cast<long long>(rand_[i]), static_cast<long long>(cand_[i]));
            std::abort();
        }
    }
}

}  // namespace

int main() {
    DevRng rng(0x505D9C0FFEE12345ULL);

    // Small brute-force check for bits in [0, 8]
    for (uint32_t bits = 0; bits <= 8; ++bits) {
        size_t n = size_t{1} << bits;
        int64_t lim = safe_bound(bits);
        std::vector<int64_t> a(n), b(n);
        for (size_t i = 0; i < n; ++i) {
            a[i] = rng.range(-lim, lim);
            b[i] = rng.range(-lim, lim);
        }
        run_case(bits, a, b, "small");
    }

    // Medium sizes
    for (uint32_t bits : {9u, 12u, 15u, 16u}) {
        size_t n = size_t{1} << bits;
        int64_t lim = safe_bound(bits);
        std::vector<int64_t> a(n), b(n);
        for (size_t i = 0; i < n; ++i) {
            a[i] = rng.range(-lim, lim);
            b[i] = rng.range(-lim, lim);
        }
        run_case(bits, a, b, "medium");
    }

    // Reuse output buffers A -> B -> A
    {
        uint32_t bits = 10;
        size_t n = size_t{1} << bits;
        int64_t lim = safe_bound(bits);
        std::vector<int64_t> a1(n), b1(n), a2(n), b2(n);
        for (size_t i = 0; i < n; ++i) {
            a1[i] = rng.range(-lim, lim);
            b1[i] = rng.range(-lim, lim);
            a2[i] = rng.range(-lim, lim);
            b2[i] = rng.range(-lim, lim);
        }
        std::vector<int64_t> ror1(n), rand1(n), ror2(n), rand2(n), cor(n), cand_(n);
        ref::solve_sos_or_and_conv(bits, a1.data(), b1.data(), ror1.data(), rand1.data());
        ref::solve_sos_or_and_conv(bits, a2.data(), b2.data(), ror2.data(), rand2.data());
        cand::solve_sos_or_and_conv(bits, a1.data(), b1.data(), cor.data(), cand_.data());
        assert(cor == ror1 && cand_ == rand1);
        cand::solve_sos_or_and_conv(bits, a2.data(), b2.data(), cor.data(), cand_.data());
        assert(cor == ror2 && cand_ == rand2);
        cand::solve_sos_or_and_conv(bits, a1.data(), b1.data(), cor.data(), cand_.data());
        assert(cor == ror1 && cand_ == rand1);
    }

    std::printf("dev_verify PASSED\n");
    return 0;
}
