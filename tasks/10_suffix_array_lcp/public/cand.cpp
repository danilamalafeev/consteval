#include "interface.hpp"

#include <algorithm>
#include <utility>
#include <vector>

namespace TASK_NS {

namespace {

struct SuffixArray {
    int n;
    std::vector<int> sa, rk, lcp;
    std::vector<std::vector<int>> st;

    SuffixArray(const char* s, size_t len) : n(static_cast<int>(len)) {
        if (n == 0) return;
        int m = n + 1;
        sa.resize(m);
        rk.resize(m);
        for (int i = 0; i < n; ++i) {
            rk[i] = static_cast<unsigned char>(s[i]) + 1;
        }
        rk[n] = 0;

        int classes = 257;
        std::vector<int> cnt(std::max(classes, m), 0), p2(m), nrk(m);
        for (int i = 0; i < m; ++i) cnt[rk[i]]++;
        for (int i = 1; i < classes; ++i) cnt[i] += cnt[i - 1];
        for (int i = m - 1; i >= 0; --i) sa[--cnt[rk[i]]] = i;

        for (int k = 1; k < m; k <<= 1) {
            for (int i = 0; i < m; ++i) {
                p2[i] = sa[i] - k;
                if (p2[i] < 0) p2[i] += m;
            }
            std::fill(cnt.begin(), cnt.begin() + classes, 0);
            for (int i = 0; i < m; ++i) cnt[rk[p2[i]]]++;
            for (int i = 1; i < classes; ++i) {
                cnt[i] += cnt[i - 1];
            }
            for (int i = m - 1; i >= 0; --i) {
                sa[--cnt[rk[p2[i]]]] = p2[i];
            }

            nrk[sa[0]] = 0;
            classes = 1;
            for (int i = 1; i < m; ++i) {
                std::pair<int, int> cur = {rk[sa[i]], rk[(sa[i] + k) % m]};
                std::pair<int, int> prev = {rk[sa[i - 1]],
                                            rk[(sa[i - 1] + k) % m]};
                if (cur != prev) classes++;
                nrk[sa[i]] = classes - 1;
            }
            rk.swap(nrk);
            if (classes == m) break;
        }

        sa.erase(sa.begin());
        rk.resize(n);
        for (int i = 0; i < n; ++i) rk[sa[i]] = i;

        lcp.assign(n, 0);
        for (int i = 0, h = 0; i < n; ++i) {
            if (rk[i] == n - 1) {
                h = 0;
                continue;
            }
            int j = sa[rk[i] + 1];
            while (i + h < n && j + h < n && s[i + h] == s[j + h]) {
                ++h;
            }
            lcp[rk[i]] = h;
            if (h > 0) --h;
        }

        if (n > 1) {
            int deg = 31 - __builtin_clz(n - 1);
            st.assign(deg + 1, std::vector<int>(n - 1));
            for (int i = 0; i < n - 1; ++i) st[0][i] = lcp[i];
            for (int k = 1; k <= deg; ++k) {
                for (int i = 0; i + (1 << k) - 1 < n - 1; ++i) {
                    st[k][i] = std::min(st[k - 1][i],
                                        st[k - 1][i + (1 << (k - 1))]);
                }
            }
        }
    }

    int lcp_query(int i, int j) const {
        if (i == j) return n - i;
        int ri = rk[i], rj = rk[j];
        if (ri > rj) std::swap(ri, rj);
        int k = 31 - __builtin_clz(rj - ri);
        return std::min(st[k][ri], st[k][rj - (1 << k)]);
    }

    int cmp_sub(int l1, int r1, int l2, int r2) const {
        int len1 = r1 - l1 + 1, len2 = r2 - l2 + 1;
        int common = std::min({lcp_query(l1, l2), len1, len2});
        if (common == len1 && common == len2) return 0;
        if (common == len1) return -1;
        if (common == len2) return 1;
        return rk[l1] < rk[l2] ? -1 : 1;
    }
};

}  // namespace

struct Context {
    SuffixArray sa;
    Context(const char* s, size_t n) : sa(s, n) {}
};

Context* create(const char* s, size_t n, int32_t* out_sa, int32_t* out_lcp) {
    auto* ctx = new Context(s, n);
    for (size_t i = 0; i < n; ++i) {
        out_sa[i] = static_cast<int32_t>(ctx->sa.sa[i]);
        out_lcp[i] = static_cast<int32_t>(ctx->sa.lcp[i]);
    }
    return ctx;
}

int32_t query_lcp(const Context* ctx, int32_t i, int32_t j) {
    return static_cast<int32_t>(ctx->sa.lcp_query(i, j));
}

int32_t compare_substrings(const Context* ctx, int32_t l1, int32_t r1,
                           int32_t l2, int32_t r2) {
    return static_cast<int32_t>(ctx->sa.cmp_sub(l1, r1, l2, r2));
}

void destroy(Context* ctx) {
    delete ctx;
}

}  // namespace TASK_NS
