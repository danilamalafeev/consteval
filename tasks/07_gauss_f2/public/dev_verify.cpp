#include <bit>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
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

static size_t calc_words(size_t m) { return (m + 63) / 64; }

static uint64_t tail_mask(size_t m) {
    size_t rem = m & 63;
    return rem == 0 ? ~0ULL : ((1ULL << rem) - 1ULL);
}

static bool check_valid(size_t n, size_t m, const uint64_t* a, size_t rw,
                        const uint8_t* b, int32_t ref_rank,
                        int32_t cand_rank, const uint64_t* x) {
    if (cand_rank != ref_rank) {
        std::fprintf(stderr, "rank mismatch: ref=%d cand=%d (n=%zu m=%zu)\n",
                     ref_rank, cand_rank, n, m);
        return false;
    }
    if (cand_rank < 0) return true;
    if (m == 0) return true;
    if (rw > 0) {
        uint64_t mask = tail_mask(m);
        if ((x[rw - 1] & ~mask) != 0) {
            std::fprintf(stderr, "trailing bits non-zero (n=%zu m=%zu)\n", n, m);
            return false;
        }
        for (size_t i = 0; i < n; ++i) {
            unsigned parity = 0;
            const uint64_t* row = a + i * rw;
            for (size_t w = 0; w + 1 < rw; ++w) {
                parity ^= static_cast<unsigned>(std::popcount(row[w] & x[w]) & 1);
            }
            parity ^= static_cast<unsigned>(std::popcount((row[rw - 1] & mask) & x[rw - 1]) & 1);
            if (parity != static_cast<unsigned>(b[i] & 1u)) {
                std::fprintf(stderr, "equation %zu failed (n=%zu m=%zu)\n", i, n, m);
                return false;
            }
        }
    }
    return true;
}

static void run_case(size_t n, size_t m, const std::vector<uint64_t>& a,
                     const std::vector<uint8_t>& b, const char* tag) {
    size_t rw = calc_words(m);
    std::vector<uint64_t> rx(rw, ~0ULL), cx(rw, ~0ULL);
    int32_t rr = ref::solve_gauss_f2(n, m, a.data(), rw, b.data(), rx.data());
    int32_t cr = cand::solve_gauss_f2(n, m, a.data(), rw, b.data(), cx.data());
    if (!check_valid(n, m, a.data(), rw, b.data(), rr, cr, cx.data())) {
        std::fprintf(stderr, "FAIL [%s]\n", tag);
        std::abort();
    }
    if (n == 0 && rw > 0) {
        for (size_t w = 0; w < rw; ++w) {
            if (cx[w] != 0) {
                std::fprintf(stderr, "FAIL [%s]: n==0 output not zeroed\n", tag);
                std::abort();
            }
        }
    }
}

}  // namespace

int main() {
    // Edge cases
    run_case(0, 0, {}, {}, "0x0");
    run_case(0, 65, {}, {}, "0x65");
    run_case(3, 0, {}, {0, 2, 4}, "3x0_ok");
    run_case(3, 0, {}, {0, 3, 0}, "3x0_bad");

    // Small random + trailing garbage tests
    DevRng rng(0xD07CAFE12345678ULL);
    const size_t dims[] = {1, 2, 7, 16, 33, 63, 64, 65, 129, 256};
    for (size_t n : dims) {
        for (size_t m : {size_t{1}, size_t{7}, size_t{63}, size_t{64}, size_t{65}, size_t{130}}) {
            size_t rw = calc_words(m);
            std::vector<uint64_t> a(n * rw, 0);
            std::vector<uint8_t> b(n, 0);
            for (auto& v : a) v = rng.next();
            for (auto& v : b) v = static_cast<uint8_t>(rng.next() & 0xFFu);
            run_case(n, m, a, b, "rand_consistent_or_not");

            // Force consistent system using random x_true
            std::vector<uint64_t> xt(rw, 0);
            uint64_t mask = tail_mask(m);
            for (size_t w = 0; w < rw; ++w) xt[w] = rng.next();
            xt[rw - 1] &= mask;
            for (size_t i = 0; i < n; ++i) {
                unsigned p = 0;
                for (size_t w = 0; w + 1 < rw; ++w) p ^= std::popcount(a[i * rw + w] & xt[w]) & 1;
                p ^= std::popcount((a[i * rw + rw - 1] & mask) & xt[rw - 1]) & 1;
                b[i] = static_cast<uint8_t>(p | ((rng.next() & 0x7Fu) << 1));
            }
            run_case(n, m, a, b, "rand_forced_consistent");
        }
    }

    // Reused output buffer A -> B -> A
    {
        size_t n = 40, m = 70, rw = calc_words(m);
        std::vector<uint64_t> a1(n * rw), a2(n * rw), x(rw, ~0ULL);
        std::vector<uint8_t> b1(n), b2(n);
        for (auto& v : a1) v = rng.next();
        for (auto& v : a2) v = rng.next();
        for (auto& v : b1) v = static_cast<uint8_t>(rng.next() & 1u);
        for (auto& v : b2) v = static_cast<uint8_t>(rng.next() & 1u);
        std::vector<uint64_t> r1(rw, ~0ULL), r2(rw, ~0ULL);
        int32_t rr1 = ref::solve_gauss_f2(n, m, a1.data(), rw, b1.data(), r1.data());
        int32_t rr2 = ref::solve_gauss_f2(n, m, a2.data(), rw, b2.data(), r2.data());
        int32_t c1 = cand::solve_gauss_f2(n, m, a1.data(), rw, b1.data(), x.data());
        assert(check_valid(n, m, a1.data(), rw, b1.data(), rr1, c1, x.data()));
        int32_t c2 = cand::solve_gauss_f2(n, m, a2.data(), rw, b2.data(), x.data());
        assert(check_valid(n, m, a2.data(), rw, b2.data(), rr2, c2, x.data()));
        int32_t c3 = cand::solve_gauss_f2(n, m, a1.data(), rw, b1.data(), x.data());
        assert(check_valid(n, m, a1.data(), rw, b1.data(), rr1, c3, x.data()));
    }

    std::printf("dev_verify PASSED\n");
    return 0;
}
