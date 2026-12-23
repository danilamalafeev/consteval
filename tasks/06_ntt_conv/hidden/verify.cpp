#include <climits>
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

constexpr int64_t MOD = 998244353LL;

int64_t norm(int64_t x) {
    int64_t r = x % MOD;
    return r < 0 ? r + MOD : r;
}

std::vector<int64_t> brute_conv(const std::vector<int64_t>& a, const std::vector<int64_t>& b) {
    if (a.empty() || b.empty()) return {};
    std::vector<int64_t> res(a.size() + b.size() - 1, 0);
    for (size_t i = 0; i < a.size(); ++i) {
        __int128 ai = norm(a[i]);
        for (size_t j = 0; j < b.size(); ++j) {
            __int128 s = static_cast<__int128>(res[i + j]) + ai * norm(b[j]);
            res[i + j] = static_cast<int64_t>(s % MOD);
        }
    }
    return res;
}

void check_case(const char* tag, const std::vector<int64_t>& a_vec,
                const std::vector<int64_t>& b_vec, bool use_brute,
                int64_t* a_ext = nullptr, int64_t* b_ext = nullptr, int64_t* o_ext = nullptr) {
    size_t n = a_vec.size(), m = b_vec.size();
    size_t out_sz = (n && m) ? (n + m - 1) : 0;
    bool owned = (a_ext == nullptr && b_ext == nullptr && o_ext == nullptr);

    int64_t* ab = owned ? (n ? new int64_t[n] : nullptr) : a_ext;
    int64_t* bb = owned ? (m ? new int64_t[m] : nullptr) : b_ext;
    int64_t* rb = out_sz ? new int64_t[out_sz] : nullptr;
    int64_t* cb = owned ? (out_sz ? new int64_t[out_sz] : nullptr) : o_ext;

    for (size_t i = 0; i < n; ++i) ab[i] = a_vec[i];
    for (size_t i = 0; i < m; ++i) bb[i] = b_vec[i];
    for (size_t i = 0; i < out_sz; ++i) { rb[i] = -1; cb[i] = -2; }

    ref::ntt_convolve(ab, n, bb, m, rb);
    cand::ntt_convolve(ab, n, bb, m, cb);

    for (size_t i = 0; i < n; ++i) {
        if (ab[i] != a_vec[i]) {
            std::fprintf(stderr, "VERIFY_FAIL [%s] input a mutated at %zu\n", tag, i);
            std::exit(1);
        }
    }
    for (size_t i = 0; i < m; ++i) {
        if (bb[i] != b_vec[i]) {
            std::fprintf(stderr, "VERIFY_FAIL [%s] input b mutated at %zu\n", tag, i);
            std::exit(1);
        }
    }
    if (use_brute) {
        auto exp = brute_conv(a_vec, b_vec);
        for (size_t i = 0; i < out_sz; ++i) {
            if (rb[i] != exp[i]) {
                std::fprintf(stderr, "VERIFY_FAIL [%s] ref_vs_brute i=%zu ref=%lld exp=%lld\n",
                             tag, i, static_cast<long long>(rb[i]), static_cast<long long>(exp[i]));
                std::exit(1);
            }
        }
    }
    for (size_t i = 0; i < out_sz; ++i) {
        if (cb[i] < 0 || cb[i] >= MOD || cb[i] != rb[i]) {
            std::fprintf(stderr, "VERIFY_FAIL [%s] n=%zu m=%zu i=%zu got=%lld exp=%lld\n",
                         tag, n, m, i, static_cast<long long>(cb[i]), static_cast<long long>(rb[i]));
            std::exit(1);
        }
    }

    delete[] rb;
    if (owned) { delete[] ab; delete[] bb; delete[] cb; }
}

}  // namespace

int main() {
    bench_rng::Xoshiro256ss rng(0x2026122300060006ULL);

    // Layer 1: exhaustive small sizes 0..5 + extreme values
    const int64_t extremes[] = {
        0, 1, -1, MOD - 1, MOD, MOD + 1, -MOD, -MOD - 1,
        INT32_MIN, INT32_MAX, 1000000000000000LL, -1000000000000000LL
    };
    const size_t num_ext = sizeof(extremes) / sizeof(extremes[0]);
    for (size_t n = 0; n <= 5; ++n) {
        for (size_t m = 0; m <= 5; ++m) {
            std::vector<int64_t> a(n), b(m);
            for (size_t t = 0; t < 4; ++t) {
                for (size_t i = 0; i < n; ++i) a[i] = t == 0 ? extremes[(i + t) % num_ext] : rng.range_i64(-1000000000000000LL, 1000000000000000LL);
                for (size_t i = 0; i < m; ++i) b[i] = t == 0 ? extremes[(i * 3 + 1) % num_ext] : rng.range_i64(-1000000000000000LL, 1000000000000000LL);
                check_case("small", a, b, true);
            }
        }
    }

    // Layer 2: boundary sizes and powers of two +-1
    const size_t b_sizes[] = {
        0, 1, 2, 7, 8, 9, 15, 16, 17, 31, 32, 33, 63, 64, 65,
        127, 128, 129, 255, 256, 257, 511, 512, 513, 1023, 1024, 1025, 2047, 2048, 2049, 4095, 4096, 4097
    };
    for (size_t n : b_sizes) {
        std::vector<int64_t> a(n), b(n > 0 ? n : 1);
        for (size_t i = 0; i < a.size(); ++i) a[i] = (i % 7 == 0) ? extremes[i % num_ext] : rng.range_i64(-1000000000000000LL, 1000000000000000LL);
        for (size_t i = 0; i < b.size(); ++i) b[i] = (i % 5 == 0) ? extremes[(i + 2) % num_ext] : rng.range_i64(-1000000000000000LL, 1000000000000000LL);
        check_case("boundary_same", a, b, n <= 129);
        if (n > 0) {
            std::vector<int64_t> c(1, extremes[n % num_ext]);
            check_case("boundary_1_n", c, a, n <= 129);
            check_case("boundary_n_1", a, c, n <= 129);
        }
    }

    // Layer 3: stress 60 random tests (balanced + asymmetric + all-max/all-zero)
    for (int tc = 0; tc < 60; ++tc) {
        size_t n = static_cast<size_t>(rng.range_i64(1, tc % 4 == 0 ? 4096 : 1024));
        size_t m = static_cast<size_t>(rng.range_i64(1, tc % 3 == 0 ? 64 : 1024));
        std::vector<int64_t> a(n), b(m);
        for (size_t i = 0; i < n; ++i) a[i] = tc == 0 ? MOD - 1 : (tc == 1 ? 0 : rng.range_i64(-1000000000000000LL, 1000000000000000LL));
        for (size_t i = 0; i < m; ++i) b[i] = tc == 0 ? MOD - 1 : (tc == 1 ? 0 : rng.range_i64(-1000000000000000LL, 1000000000000000LL));
        check_case("stress", a, b, false);
    }

    // Layer 4: A -> B -> A reuse at identical heap addresses
    constexpr size_t R = 130;
    std::vector<int64_t> a1(R), b1(R), a2(R), b2(R);
    for (size_t i = 0; i < R; ++i) {
        a1[i] = rng.range_i64(-1000000000000LL, 1000000000000LL);
        b1[i] = rng.range_i64(-1000000000000LL, 1000000000000LL);
        a2[i] = extremes[i % num_ext];
        b2[i] = extremes[(i + 5) % num_ext];
    }
    int64_t* ap = new int64_t[R];
    int64_t* bp = new int64_t[R];
    int64_t* op = new int64_t[2 * R - 1];
    check_case("reuse_A1", a1, b1, true, ap, bp, op);
    check_case("reuse_B", a2, b2, true, ap, bp, op);
    check_case("reuse_A2", a1, b1, true, ap, bp, op);
    delete[] ap; delete[] bp; delete[] op;

    std::printf("verify OK\n");
    return 0;
}
