#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "common/rng.hpp"

#define TASK_NS ref
#include "interface.hpp"
#undef TASK_NS
#define TASK_NS cand
#include "interface.hpp"
#undef TASK_NS

namespace {

static int64_t safe_lim(uint32_t bits) {
    // Keep (N * M)^2 < 2^61 => N * M < 2^30.5
    uint64_t n = 1ULL << bits;
    uint64_t lim = (1ULL << 30) / n;
    return static_cast<int64_t>(std::min<uint64_t>(lim, 10000));
}

static void brute_conv(uint32_t bits, const std::vector<int64_t>& a,
                       const std::vector<int64_t>& b,
                       std::vector<int64_t>& out_or,
                       std::vector<int64_t>& out_and) {
    size_t n = size_t{1} << bits;
    out_or.assign(n, 0);
    out_and.assign(n, 0);
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = 0; j < n; ++j) {
            int64_t p = a[i] * b[j];
            out_or[i | j] += p;
            out_and[i & j] += p;
        }
    }
}

static void run_exact_case(uint32_t bits, const std::vector<int64_t>& a_in,
                           const std::vector<int64_t>& b_in,
                           const char* tag, bool check_brute = false) {
    size_t n = size_t{1} << bits;
    int64_t* a = new int64_t[n];
    int64_t* b = new int64_t[n];
    int64_t* ror = new int64_t[n];
    int64_t* rand_ = new int64_t[n];
    int64_t* cor = new int64_t[n];
    int64_t* cand_ = new int64_t[n];
    for (size_t i = 0; i < n; ++i) {
        a[i] = a_in[i];
        b[i] = b_in[i];
        ror[i] = rand_[i] = INT64_C(0x55AA55AA55AA55AA);
        cor[i] = cand_[i] = INT64_C(-0x33CC33CC33CC33CC);
    }

    ref::solve_sos_or_and_conv(bits, a, b, ror, rand_);
    cand::solve_sos_or_and_conv(bits, a, b, cor, cand_);

    bool ok = true;
    if (check_brute) {
        std::vector<int64_t> bor, band;
        brute_conv(bits, a_in, b_in, bor, band);
        for (size_t i = 0; i < n; ++i) {
            if (ror[i] != bor[i] || rand_[i] != band[i]) {
                std::fprintf(stderr, "FAIL [ref vs brute %s]: bits=%u idx=%zu\n", tag, bits, i);
                ok = false;
                break;
            }
        }
    }
    if (ok) {
        for (size_t i = 0; i < n; ++i) {
            if (cor[i] != ror[i] || cand_[i] != rand_[i]) {
                std::fprintf(stderr, "FAIL [%s]: bits=%u idx=%zu or=(%lld vs %lld) and=(%lld vs %lld)\n",
                             tag, bits, i,
                             static_cast<long long>(ror[i]), static_cast<long long>(cor[i]),
                             static_cast<long long>(rand_[i]), static_cast<long long>(cand_[i]));
                ok = false;
                break;
            }
        }
    }

    delete[] a;
    delete[] b;
    delete[] ror;
    delete[] rand_;
    delete[] cor;
    delete[] cand_;
    if (!ok) std::exit(1);
}

}  // namespace

int main() {
    bench_rng::Xoshiro256ss rng(0x505D912345ABCDEFULL);

    // Layer 1: Exhaustive small cubes (bits=0,1 over {-1,0,1}; bits=2 over {0,1}; bits=0..8 random brute)
    for (int a0 = -1; a0 <= 1; ++a0) {
        for (int b0 = -1; b0 <= 1; ++b0) {
            run_exact_case(0, {a0}, {b0}, "exh_b0", true);
        }
    }
    for (uint32_t am = 0; am < 9; ++am) {
        for (uint32_t bm = 0; bm < 9; ++bm) {
            std::vector<int64_t> a = {static_cast<int64_t>(am % 3) - 1, static_cast<int64_t>(am / 3) - 1};
            std::vector<int64_t> b = {static_cast<int64_t>(bm % 3) - 1, static_cast<int64_t>(bm / 3) - 1};
            run_exact_case(1, a, b, "exh_b1", true);
        }
    }
    for (uint32_t am = 0; am < 16; ++am) {
        for (uint32_t bm = 0; bm < 16; ++bm) {
            std::vector<int64_t> a(4), b(4);
            for (int i = 0; i < 4; ++i) {
                a[i] = static_cast<int64_t>((am >> i) & 1u);
                b[i] = static_cast<int64_t>((bm >> i) & 1u);
            }
            run_exact_case(2, a, b, "exh_b2", true);
        }
    }
    for (uint32_t bits = 2; bits <= 8; ++bits) {
        size_t n = size_t{1} << bits;
        int64_t lim = safe_lim(bits);
        int reps = (bits <= 4) ? 40 : 8;
        for (int t = 0; t < reps; ++t) {
            std::vector<int64_t> a(n), b(n);
            for (size_t i = 0; i < n; ++i) {
                a[i] = rng.range_i64(-lim, lim);
                b[i] = rng.range_i64(-lim, lim);
            }
            run_exact_case(bits, a, b, "brute_small", true);
        }
    }

    // Layer 2: Anti-tests across tile/unroll/size boundaries
    for (uint32_t bits : {0u, 1u, 2u, 3u, 4u, 7u, 8u, 9u, 10u, 11u, 12u, 15u, 16u, 17u, 19u}) {
        size_t n = size_t{1} << bits;
        int64_t lim = safe_lim(bits);
        std::vector<int64_t> a(n, 0), b(n, 0);
        // Zeroes
        run_exact_case(bits, a, b, "zeros");
        // Single impulses
        a[0] = lim; b[n - 1] = -lim;
        run_exact_case(bits, a, b, "impulse_edges");
        a[0] = 0; b[n - 1] = 0;
        a[n / 2] = lim / 2 + 1; b[n / 2] = lim / 2 + 1;
        run_exact_case(bits, a, b, "impulse_mid");
        // Alternating maximal safe values (checks signed cancellation & overflow headroom)
        for (size_t i = 0; i < n; ++i) {
            a[i] = (i & 1) ? -lim : lim;
            b[i] = ((i >> 1) & 1) ? -lim : lim;
        }
        run_exact_case(bits, a, b, "alternating_max");
        // Negative only
        for (size_t i = 0; i < n; ++i) {
            a[i] = -lim;
            b[i] = -lim;
        }
        run_exact_case(bits, a, b, "all_neg");
    }

    // Layer 3: Stress (50 random tests with sparse, dense, skewed distributions)
    for (int t = 0; t < 50; ++t) {
        uint32_t bits = static_cast<uint32_t>(rng.range_i64(0, 15));
        size_t n = size_t{1} << bits;
        int64_t lim = safe_lim(bits);
        std::vector<int64_t> a(n, 0), b(n, 0);
        if (t % 3 == 0) {
            size_t nnz = std::max<size_t>(1, n / 8);
            for (size_t k = 0; k < nnz; ++k) {
                a[static_cast<size_t>(rng.bounded(n))] = rng.range_i64(-lim, lim);
                b[static_cast<size_t>(rng.bounded(n))] = rng.range_i64(-lim, lim);
            }
        } else {
            for (size_t i = 0; i < n; ++i) {
                a[i] = rng.range_i64(-lim, lim);
                b[i] = rng.range_i64(-lim, lim);
            }
        }
        run_exact_case(bits, a, b, "stress");
    }

    // Layer 4: Buffer reuse A -> B -> A on exact same out_or / out_and pointers
    {
        uint32_t bits = 12;
        size_t n = size_t{1} << bits;
        int64_t lim = safe_lim(bits);
        std::vector<int64_t> a1(n), b1(n), a2(n), b2(n);
        for (size_t i = 0; i < n; ++i) {
            a1[i] = rng.range_i64(-lim, lim);
            b1[i] = rng.range_i64(-lim, lim);
            a2[i] = rng.range_i64(-lim, lim);
            b2[i] = rng.range_i64(-lim, lim);
        }
        std::vector<int64_t> ror1(n), rand1(n), ror2(n), rand2(n);
        ref::solve_sos_or_and_conv(bits, a1.data(), b1.data(), ror1.data(), rand1.data());
        ref::solve_sos_or_and_conv(bits, a2.data(), b2.data(), ror2.data(), rand2.data());
        int64_t* cor = new int64_t[n];
        int64_t* cand_ = new int64_t[n];
        auto eq = [&](const std::vector<int64_t>& eo, const std::vector<int64_t>& ea) {
            for (size_t i = 0; i < n; ++i) {
                if (cor[i] != eo[i] || cand_[i] != ea[i]) return false;
            }
            return true;
        };
        cand::solve_sos_or_and_conv(bits, a1.data(), b1.data(), cor, cand_);
        bool ok = eq(ror1, rand1);
        cand::solve_sos_or_and_conv(bits, a2.data(), b2.data(), cor, cand_);
        ok = ok && eq(ror2, rand2);
        cand::solve_sos_or_and_conv(bits, a1.data(), b1.data(), cor, cand_);
        ok = ok && eq(ror1, rand1);
        delete[] cor;
        delete[] cand_;
        if (!ok) {
            std::fprintf(stderr, "FAIL [reuse A->B->A]\n");
            return 1;
        }
    }

    std::printf("08_sos_dp_conv hidden verify PASSED\n");
    return 0;
}
