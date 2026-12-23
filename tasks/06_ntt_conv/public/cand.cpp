#include "interface.hpp"

#include <utility>
#include <vector>

namespace TASK_NS {

namespace {

using ll = long long;
constexpr ll NTT_MOD = 998244353;
constexpr ll NTT_G = 3;

// Adapted from teambook/content/math/fft_ntt.hpp
ll ntt_pow(ll a, ll p) {
    ll res = 1;
    a %= NTT_MOD;
    if (a < 0) a += NTT_MOD;
    while (p > 0) {
        if (p & 1) res = res * a % NTT_MOD;
        a = a * a % NTT_MOD;
        p >>= 1;
    }
    return res;
}

void ntt(std::vector<ll>& a, bool invert) {
    int n = static_cast<int>(a.size());
    for (int i = 1, j = 0; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (int len = 2; len <= n; len <<= 1) {
        ll wlen = ntt_pow(NTT_G, (NTT_MOD - 1) / len);
        if (invert) wlen = ntt_pow(wlen, NTT_MOD - 2);
        for (int i = 0; i < n; i += len) {
            ll w = 1;
            for (int j = 0; j < len / 2; j++) {
                ll u = a[i + j];
                ll v = a[i + j + len / 2] * w % NTT_MOD;
                ll s = u + v;
                a[i + j] = s < NTT_MOD ? s : s - NTT_MOD;
                ll d = u - v;
                a[i + j + len / 2] = d >= 0 ? d : d + NTT_MOD;
                w = w * wlen % NTT_MOD;
            }
        }
    }
    if (invert) {
        ll inv_n = ntt_pow(n, NTT_MOD - 2);
        for (ll& x : a) x = x * inv_n % NTT_MOD;
    }
}

std::vector<ll> ntt_multiply(const int64_t* a, size_t n_in,
                             const int64_t* b, size_t m_in) {
    if (n_in == 0 || m_in == 0) return {};
    size_t res_sz = n_in + m_in - 1;
    size_t n = 1;
    while (n < res_sz) n <<= 1;
    std::vector<ll> fa(n, 0), fb(n, 0);
    for (size_t i = 0; i < n_in; i++) {
        ll x = static_cast<ll>(a[i]) % NTT_MOD;
        fa[i] = x < 0 ? x + NTT_MOD : x;
    }
    for (size_t i = 0; i < m_in; i++) {
        ll x = static_cast<ll>(b[i]) % NTT_MOD;
        fb[i] = x < 0 ? x + NTT_MOD : x;
    }
    ntt(fa, false);
    ntt(fb, false);
    for (size_t i = 0; i < n; i++) fa[i] = fa[i] * fb[i] % NTT_MOD;
    ntt(fa, true);
    fa.resize(res_sz);
    return fa;
}

}  // namespace

void ntt_convolve(const int64_t* a, size_t n, const int64_t* b, size_t m, int64_t* out) {
    if (n == 0 || m == 0) return;
    auto res = ntt_multiply(a, n, b, m);
    for (size_t i = 0; i < res.size(); ++i) {
        out[i] = static_cast<int64_t>(res[i]);
    }
}

}  // namespace TASK_NS
