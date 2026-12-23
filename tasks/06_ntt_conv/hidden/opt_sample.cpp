#include "interface.hpp"

#include <cstdint>
#include <vector>

namespace TASK_NS {

namespace {

constexpr uint32_t MOD = 998244353U;
constexpr uint32_t MOD2 = MOD * 2U;
// MOD * N_PRIME == -1 (mod 2^32) since MOD = k*2^23 + 1 and N_PRIME = MOD - 2.
constexpr uint32_t N_PRIME = 998244351U;
constexpr uint32_t R2 = 932051910U;  // (2^64) mod MOD
constexpr uint32_t G = 3U;

inline uint32_t redc_lazy(uint64_t x) {
    uint32_t t = static_cast<uint32_t>(x) * N_PRIME;
    return static_cast<uint32_t>((x + static_cast<uint64_t>(t) * MOD) >> 32);
}

inline uint32_t redc(uint64_t x) {
    uint32_t r = redc_lazy(x);
    return r >= MOD ? r - MOD : r;
}

inline uint32_t mont_mul_lazy(uint32_t a, uint32_t b) {
    return redc_lazy(static_cast<uint64_t>(a) * b);
}

inline uint32_t mont_mul(uint32_t a, uint32_t b) {
    return redc(static_cast<uint64_t>(a) * b);
}

inline uint32_t to_mont(uint32_t x) {
    return mont_mul(x, R2);
}

inline uint32_t norm2(uint32_t x) {
    return x >= MOD2 ? x - MOD2 : x;
}

inline uint32_t norm1(uint32_t x) {
    return x >= MOD ? x - MOD : x;
}

uint32_t mod_pow_mont(uint32_t base, uint32_t exp) {
    uint32_t res = to_mont(1U);
    while (exp > 0) {
        if (exp & 1U) res = mont_mul(res, base);
        base = mont_mul(base, base);
        exp >>= 1;
    }
    return res;
}

inline uint32_t reduce_i64(int64_t x) {
    int64_t r = x % static_cast<int64_t>(MOD);
    return static_cast<uint32_t>(r < 0 ? r + static_cast<int64_t>(MOD) : r);
}

void build_roots(size_t n, std::vector<uint32_t>& rt, std::vector<uint32_t>& irt) {
    rt.resize(n);
    irt.resize(n);
    uint32_t one = to_mont(1U);
    uint32_t g_mont = to_mont(G);
    uint32_t ig_mont = mod_pow_mont(g_mont, MOD - 2U);
    for (size_t len = 1; len < n; len <<= 1) {
        uint32_t wlen = mod_pow_mont(g_mont, (MOD - 1U) / static_cast<uint32_t>(len << 1));
        uint32_t iwlen = mod_pow_mont(ig_mont, (MOD - 1U) / static_cast<uint32_t>(len << 1));
        uint32_t w = one, iw = one;
        for (size_t j = 0; j < len; ++j) {
            rt[len + j] = w;
            irt[len + j] = iw;
            w = mont_mul(w, wlen);
            iw = mont_mul(iw, iwlen);
        }
    }
}

void dif(uint32_t* __restrict a, size_t n, const uint32_t* __restrict rt) {
    for (size_t len = n >> 1; len >= 1; len >>= 1) {
        size_t step = len << 1;
        const uint32_t* wptr = rt + len;
        for (size_t i = 0; i < n; i += step) {
            uint32_t* p0 = a + i;
            uint32_t* p1 = p0 + len;
            for (size_t j = 0; j < len; ++j) {
                uint32_t u = p0[j];
                uint32_t v = p1[j];
                p0[j] = norm2(u + v);
                p1[j] = mont_mul_lazy(u + MOD2 - v, wptr[j]);
            }
        }
    }
}

void dit(uint32_t* __restrict a, size_t n, const uint32_t* __restrict irt) {
    for (size_t len = 1; len < n; len <<= 1) {
        size_t step = len << 1;
        const uint32_t* wptr = irt + len;
        for (size_t i = 0; i < n; i += step) {
            uint32_t* p0 = a + i;
            uint32_t* p1 = p0 + len;
            for (size_t j = 0; j < len; ++j) {
                uint32_t u = p0[j];
                uint32_t v = mont_mul_lazy(p1[j], wptr[j]);
                p0[j] = norm2(u + v);
                p1[j] = norm2(u + MOD2 - v);
            }
        }
    }
}

}  // namespace

void ntt_convolve(const int64_t* a, size_t n_in, const int64_t* b, size_t m_in, int64_t* out) {
    if (n_in == 0 || m_in == 0) return;
    size_t res_sz = n_in + m_in - 1;
    if (n_in <= 32 || m_in <= 32) {
        for (size_t i = 0; i < res_sz; ++i) out[i] = 0;
        for (size_t i = 0; i < n_in; ++i) {
            uint64_t ai = reduce_i64(a[i]);
            for (size_t j = 0; j < m_in; ++j) {
                uint64_t bj = reduce_i64(b[j]);
                uint64_t s = static_cast<uint64_t>(out[i + j]) + (ai * bj) % MOD;
                out[i + j] = static_cast<int64_t>(s >= MOD ? s - MOD : s);
            }
        }
        return;
    }

    size_t n = 1;
    while (n < res_sz) n <<= 1;

    std::vector<uint32_t> fa(n, 0), fb(n, 0), rt, irt;
    for (size_t i = 0; i < n_in; ++i) fa[i] = to_mont(reduce_i64(a[i]));
    for (size_t i = 0; i < m_in; ++i) fb[i] = to_mont(reduce_i64(b[i]));
    build_roots(n, rt, irt);

    dif(fa.data(), n, rt.data());
    dif(fb.data(), n, rt.data());
    for (size_t i = 0; i < n; ++i) fa[i] = mont_mul_lazy(fa[i], fb[i]);
    dit(fa.data(), n, irt.data());

    // Final multiply by inv(n) and exit Montgomery domain in one step:
    // mont_mul(x * R, inv(n) * R) = x * inv(n) * R; redc(...) removes R.
    uint32_t inv_n_mont = mod_pow_mont(to_mont(static_cast<uint32_t>(n)), MOD - 2U);
    for (size_t i = 0; i < res_sz; ++i) {
        out[i] = static_cast<int64_t>(redc(mont_mul(fa[i], inv_n_mont)));
    }
}

}  // namespace TASK_NS
