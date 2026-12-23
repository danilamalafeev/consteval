#include <algorithm>
#include <bit>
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

static size_t calc_words(size_t m) { return (m + 63) / 64; }

static uint64_t tail_mask(size_t m) {
    size_t rem = m & 63;
    return rem == 0 ? ~0ULL : ((1ULL << rem) - 1ULL);
}

static bool check_valid(size_t n, size_t m, const uint64_t* a, size_t rw,
                        const uint8_t* b, int32_t ref_rank,
                        int32_t cand_rank, const uint64_t* x,
                        const char* tag) {
    if (cand_rank != ref_rank) {
        std::fprintf(stderr, "FAIL [%s]: rank mismatch ref=%d cand=%d (n=%zu m=%zu)\n",
                     tag, ref_rank, cand_rank, n, m);
        return false;
    }
    if (cand_rank < 0) return true;
    if (m == 0) return true;
    uint64_t mask = tail_mask(m);
    if ((x[rw - 1] & ~mask) != 0) {
        std::fprintf(stderr, "FAIL [%s]: trailing bits non-zero x[last]=0x%llx mask=0x%llx (n=%zu m=%zu)\n",
                     tag, static_cast<unsigned long long>(x[rw - 1]),
                     static_cast<unsigned long long>(mask), n, m);
        return false;
    }
    for (size_t i = 0; i < n; ++i) {
        unsigned p = 0;
        const uint64_t* row = a + i * rw;
        for (size_t w = 0; w + 1 < rw; ++w) {
            p ^= static_cast<unsigned>(std::popcount(row[w] & x[w]) & 1);
        }
        p ^= static_cast<unsigned>(std::popcount((row[rw - 1] & mask) & x[rw - 1]) & 1);
        if (p != static_cast<unsigned>(b[i] & 1u)) {
            std::fprintf(stderr, "FAIL [%s]: eq %zu mismatch (n=%zu m=%zu)\n", tag, i, n, m);
            return false;
        }
    }
    return true;
}

static void run_exact_case(size_t n, size_t m, const std::vector<uint64_t>& a_in,
                           const std::vector<uint8_t>& b_in, const char* tag) {
    size_t rw = calc_words(m);
    size_t a_sz = n * rw;
    uint64_t* a_buf = a_sz > 0 ? new uint64_t[a_sz] : nullptr;
    uint8_t* b_buf = n > 0 ? new uint8_t[n] : nullptr;
    uint64_t* rx = rw > 0 ? new uint64_t[rw] : nullptr;
    uint64_t* cx = rw > 0 ? new uint64_t[rw] : nullptr;
    for (size_t i = 0; i < a_sz; ++i) a_buf[i] = a_in[i];
    for (size_t i = 0; i < n; ++i) b_buf[i] = b_in[i];
    for (size_t w = 0; w < rw; ++w) {
        rx[w] = ~0ULL;
        cx[w] = ~0ULL;
    }

    int32_t rr = ref::solve_gauss_f2(n, m, a_buf, rw, b_buf, rx);
    int32_t cr = cand::solve_gauss_f2(n, m, a_buf, rw, b_buf, cx);
    bool ok = check_valid(n, m, a_buf, rw, b_buf, rr, cr, cx, tag);
    if (ok && n == 0 && rw > 0) {
        for (size_t w = 0; w < rw; ++w) {
            if (cx[w] != 0) {
                std::fprintf(stderr, "FAIL [%s]: n==0 out_x_bits[%zu] != 0\n", tag, w);
                ok = false;
                break;
            }
        }
    }
    delete[] a_buf;
    delete[] b_buf;
    delete[] rx;
    delete[] cx;
    if (!ok) std::exit(1);
}

static int32_t brute_solve_small(size_t n, size_t m, const std::vector<uint64_t>& a,
                                 const std::vector<uint8_t>& b, bool& has_sol) {
    uint32_t mask_m = (m == 0) ? 0u : ((1u << m) - 1u);
    uint32_t col_span_count = 0;
    // Count distinct linear combinations of rows to compute rank = log2(span size).
    size_t max_rows = 1u << n;
    std::vector<uint32_t> seen(1u << m, 0);
    for (uint32_t sub = 0; sub < max_rows; ++sub) {
        uint32_t v = 0;
        for (size_t i = 0; i < n; ++i) {
            if (m > 0 && ((sub >> i) & 1u)) v ^= static_cast<uint32_t>(a[i] & mask_m);
        }
        if (!seen[v]) {
            seen[v] = 1;
            ++col_span_count;
        }
    }
    int32_t rank = 0;
    while ((1u << rank) < col_span_count) ++rank;
    has_sol = false;
    uint32_t max_x = 1u << m;
    for (uint32_t x = 0; x < max_x; ++x) {
        bool ok = true;
        for (size_t i = 0; i < n; ++i) {
            uint32_t row = (m > 0) ? static_cast<uint32_t>(a[i] & mask_m) : 0u;
            unsigned p = static_cast<unsigned>(std::popcount(row & x) & 1);
            if (p != (b[i] & 1u)) {
                ok = false;
                break;
            }
        }
        if (ok) {
            has_sol = true;
            break;
        }
    }
    return has_sol ? rank : -1;
}

static void fill_consistent_b(size_t n, size_t m, const std::vector<uint64_t>& a,
                              std::vector<uint8_t>& b, bench_rng::Xoshiro256ss& rng) {
    size_t rw = calc_words(m);
    b.assign(n, 0);
    if (m == 0) return;
    uint64_t mask = tail_mask(m);
    std::vector<uint64_t> xt(rw, 0);
    for (size_t w = 0; w < rw; ++w) xt[w] = rng.next_u64();
    xt[rw - 1] &= mask;
    for (size_t i = 0; i < n; ++i) {
        unsigned p = 0;
        for (size_t w = 0; w + 1 < rw; ++w) p ^= std::popcount(a[i * rw + w] & xt[w]) & 1;
        p ^= std::popcount((a[i * rw + rw - 1] & mask) & xt[rw - 1]) & 1;
        b[i] = static_cast<uint8_t>(p | ((rng.next_u64() & 0x7Fu) << 1));
    }
}

}  // namespace

int main() {
    bench_rng::Xoshiro256ss rng(0x9A55F2BEEF123456ULL);

    // Layer 1: Exhaustive small matrices up to 3x3 (cross-checked against brute_solve_small)
    for (size_t n = 0; n <= 3; ++n) {
        for (size_t m = 0; m <= 3; ++m) {
            size_t rw = calc_words(m);
            uint32_t total_a = 1u << (n * m);
            uint32_t total_b = 1u << n;
            std::vector<uint64_t> a(n * rw, 0);
            std::vector<uint8_t> b(n, 0);
            std::vector<uint64_t> rx(rw, ~0ULL), cx(rw, ~0ULL);
            for (uint32_t am = 0; am < total_a; ++am) {
                if (m > 0) {
                    for (size_t i = 0; i < n; ++i) {
                        uint64_t row = 0;
                        for (size_t j = 0; j < m; ++j) {
                            if ((am >> (i * m + j)) & 1u) row |= (1ULL << j);
                        }
                        a[i] = row;
                    }
                }
                for (uint32_t bm = 0; bm < total_b; ++bm) {
                    for (size_t i = 0; i < n; ++i) {
                        b[i] = static_cast<uint8_t>((bm >> i) & 1u);
                    }
                    bool has_sol = false;
                    int32_t br = brute_solve_small(n, m, a, b, has_sol);
                    for (size_t w = 0; w < rw; ++w) {
                        rx[w] = ~0ULL;
                        cx[w] = ~0ULL;
                    }
                    int32_t rr = ref::solve_gauss_f2(n, m, a.data(), rw, b.data(), rx.data());
                    int32_t cr = cand::solve_gauss_f2(n, m, a.data(), rw, b.data(), cx.data());
                    if (rr != br) {
                        std::fprintf(stderr, "FAIL [ref vs brute]: n=%zu m=%zu am=%u bm=%u br=%d rr=%d\n",
                                     n, m, am, bm, br, rr);
                        return 1;
                    }
                    if (!check_valid(n, m, a.data(), rw, b.data(), rr, cr, cx.data(), "exhaustive_3x3")) {
                        return 1;
                    }
                }
            }
        }
    }

    // Layer 1b: 4x4 matrices (256 random + identity/zero/triangular) over all 16 b vectors
    {
        constexpr size_t n = 4, m = 4, rw = 1;
        std::vector<uint64_t> a(n, 0);
        std::vector<uint8_t> b(n, 0);
        std::vector<uint64_t> rx(rw, ~0ULL), cx(rw, ~0ULL);
        for (int t = 0; t < 256; ++t) {
            for (size_t i = 0; i < n; ++i) a[i] = rng.next_u64() & 0xFULL;
            for (uint32_t bm = 0; bm < 16; ++bm) {
                for (size_t i = 0; i < n; ++i) b[i] = static_cast<uint8_t>((bm >> i) & 1u);
                bool has_sol = false;
                int32_t br = brute_solve_small(n, m, a, b, has_sol);
                rx[0] = cx[0] = ~0ULL;
                int32_t rr = ref::solve_gauss_f2(n, m, a.data(), rw, b.data(), rx.data());
                int32_t cr = cand::solve_gauss_f2(n, m, a.data(), rw, b.data(), cx.data());
                if (rr != br || !check_valid(n, m, a.data(), rw, b.data(), rr, cr, cx.data(), "sample_4x4")) {
                    return 1;
                }
            }
        }
    }

    // Layer 2: Boundary anti-tests (exact sizes + trailing garbage bits)
    const size_t bounds[] = {0, 1, 2, 7, 8, 9, 15, 16, 17, 31, 32, 33, 63, 64, 65, 127, 128, 129};
    for (size_t m : bounds) {
        size_t rw = calc_words(m);
        for (size_t n : bounds) {
            if (n != m && n != 0 && n != 1 && n != 17 && n != 64 && n != 65 && n != 129) continue;
            std::vector<uint64_t> a(n * rw, 0);
            std::vector<uint8_t> b(n, 0);
            // Zero matrix, b=0 (consistent)
            run_exact_case(n, m, a, b, "zero_ok");
            if (n > 0) {
                b[n - 1] = 3u;
                run_exact_case(n, m, a, b, "zero_bad");
            }
            if (n == 0 || m == 0) continue;
            // Identity / rectangular diag
            for (size_t i = 0; i < n; ++i) {
                if (i < m) a[i * rw + (i >> 6)] |= (1ULL << (i & 63));
                b[i] = static_cast<uint8_t>((i & 1u) | 0xFEu);
            }
            // Add garbage trailing bits above m in row 0
            a[rw - 1] |= ~tail_mask(m);
            run_exact_case(n, m, a, b, "diag_garbage");
            // Random matrix with trailing garbage bits + consistent b
            for (auto& v : a) v = rng.next_u64();
            fill_consistent_b(n, m, a, b, rng);
            run_exact_case(n, m, a, b, "bounds_consistent");
            // Flip one RHS bit to probe rank-deficient inconsistency
            b[n / 2] ^= 1u;
            run_exact_case(n, m, a, b, "bounds_flipped");
        }
    }

    // Layer 2b: Special structured matrices (rank-deficient, anti-diag, triangular, alternating)
    for (size_t n : {size_t{64}, size_t{65}, size_t{129}, size_t{256}}) {
        size_t m = n;
        size_t rw = calc_words(m);
        std::vector<uint64_t> a(n * rw, 0);
        std::vector<uint8_t> b(n, 0);
        // Anti-diagonal
        for (size_t i = 0; i < n; ++i) {
            size_t j = m - 1 - i;
            a[i * rw + (j >> 6)] |= (1ULL << (j & 63));
            b[i] = static_cast<uint8_t>(rng.next_u64() & 1u);
        }
        run_exact_case(n, m, a, b, "anti_diag");
        // Upper triangular with alternating bits
        for (size_t i = 0; i < n; ++i) {
            for (size_t j = i; j < m; ++j) {
                if ((i + j) % 2 == 0) a[i * rw + (j >> 6)] |= (1ULL << (j & 63));
            }
        }
        fill_consistent_b(n, m, a, b, rng);
        run_exact_case(n, m, a, b, "upper_tri");
        // Rank-deficient (copy rows with XOR)
        for (size_t i = n / 2; i < n; ++i) {
            for (size_t w = 0; w < rw; ++w) {
                a[i * rw + w] = a[(i % (n / 2)) * rw + w] ^ a[((i + 1) % (n / 2)) * rw + w];
            }
        }
        fill_consistent_b(n, m, a, b, rng);
        run_exact_case(n, m, a, b, "rank_def_ok");
        b[n - 1] ^= 1u;
        run_exact_case(n, m, a, b, "rank_def_bad");
    }

    // Layer 3: Stress (60 tests, sparse/dense/low-rank, including 2048 boundary)
    for (int t = 0; t < 60; ++t) {
        size_t n, m;
        if (t == 58) {
            n = 2047; m = 2048;
        } else if (t == 59) {
            n = 2048; m = 2047;
        } else {
            n = static_cast<size_t>(rng.range_i64(1, 320));
            m = static_cast<size_t>(rng.range_i64(1, 320));
        }
        size_t rw = calc_words(m);
        std::vector<uint64_t> a(n * rw, 0);
        std::vector<uint8_t> b(n, 0);
        if (t % 3 == 0) {
            // Sparse matrix
            size_t nnz = std::min<size_t>(n * 3, n * m);
            for (size_t k = 0; k < nnz; ++k) {
                size_t i = static_cast<size_t>(rng.bounded(n));
                size_t j = static_cast<size_t>(rng.bounded(m));
                a[i * rw + (j >> 6)] |= (1ULL << (j & 63));
            }
        } else if (t % 3 == 1) {
            // Dense random
            for (auto& v : a) v = rng.next_u64();
        } else {
            // Very dense (~85% ones)
            for (auto& v : a) v = rng.next_u64() | rng.next_u64() | rng.next_u64();
        }
        if (t % 2 == 0) {
            fill_consistent_b(n, m, a, b, rng);
        } else {
            for (auto& v : b) v = static_cast<uint8_t>(rng.next_u64() & 0xFFu);
        }
        run_exact_case(n, m, a, b, "stress");
    }

    // Layer 4: Buffer reuse A -> B -> A on the exact same output buffer address
    {
        const size_t n = 131, m = 193, rw = calc_words(m);
        std::vector<uint64_t> a1(n * rw), a2(n * rw);
        std::vector<uint8_t> b1(n), b2(n);
        for (auto& v : a1) v = rng.next_u64();
        for (auto& v : a2) v = rng.next_u64();
        fill_consistent_b(n, m, a1, b1, rng);
        for (auto& v : b2) v = static_cast<uint8_t>(rng.next_u64() & 1u);

        std::vector<uint64_t> r1(rw, ~0ULL), r2(rw, ~0ULL);
        uint64_t* shared_x = new uint64_t[rw];
        for (size_t w = 0; w < rw; ++w) shared_x[w] = ~0ULL;

        int32_t rr1 = ref::solve_gauss_f2(n, m, a1.data(), rw, b1.data(), r1.data());
        int32_t rr2 = ref::solve_gauss_f2(n, m, a2.data(), rw, b2.data(), r2.data());
        int32_t c1 = cand::solve_gauss_f2(n, m, a1.data(), rw, b1.data(), shared_x);
        bool ok = check_valid(n, m, a1.data(), rw, b1.data(), rr1, c1, shared_x, "reuse_A1");
        int32_t c2 = cand::solve_gauss_f2(n, m, a2.data(), rw, b2.data(), shared_x);
        ok = ok && check_valid(n, m, a2.data(), rw, b2.data(), rr2, c2, shared_x, "reuse_B");
        int32_t c3 = cand::solve_gauss_f2(n, m, a1.data(), rw, b1.data(), shared_x);
        ok = ok && check_valid(n, m, a1.data(), rw, b1.data(), rr1, c3, shared_x, "reuse_A2");
        delete[] shared_x;
        if (!ok) return 1;
    }

    std::printf("07_gauss_f2 hidden verify PASSED\n");
    return 0;
}
