#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <utility>
#include <vector>

#include "common/rng.hpp"

#define TASK_NS ref
#include "interface.hpp"
#undef TASK_NS

#define TASK_NS cand
#include "interface.hpp"
#undef TASK_NS

namespace {

struct BruteTree {
    size_t n;
    std::vector<int> par, dep;
    std::vector<std::vector<int>> ch;
    std::vector<int64_t> a;

    BruteTree(size_t n, const int32_t* u, const int32_t* v, const int64_t* init)
        : n(n), par(n, -1), dep(n, 0), ch(n), a(n, 0) {
        if (n == 0) return;
        std::vector<std::vector<int>> adj(n);
        for (size_t i = 0; i + 1 < n; ++i) {
            adj[u[i]].push_back(v[i]);
            adj[v[i]].push_back(u[i]);
        }
        for (size_t i = 0; i < n; ++i) a[i] = init[i];
        std::vector<int> st = {0};
        par[0] = 0;
        for (size_t qi = 0; qi < st.size(); ++qi) {
            int x = st[qi];
            for (int y : adj[x]) {
                if (y == par[x]) continue;
                par[y] = x;
                dep[y] = dep[x] + 1;
                ch[x].push_back(y);
                st.push_back(y);
            }
        }
    }

    int64_t apply(uint32_t op, int32_t u, int32_t v, int64_t val) {
        if (op == 0 || op == 2) {
            int64_t sum = 0;
            int x = u, y = v;
            while (dep[x] > dep[y]) {
                if (op == 0) a[x] += val; else sum += a[x];
                x = par[x];
            }
            while (dep[y] > dep[x]) {
                if (op == 0) a[y] += val; else sum += a[y];
                y = par[y];
            }
            while (x != y) {
                if (op == 0) { a[x] += val; a[y] += val; } else { sum += a[x] + a[y]; }
                x = par[x];
                y = par[y];
            }
            if (op == 0) a[x] += val; else sum += a[x];
            return op == 0 ? 0 : sum;
        }
        int64_t sum = 0;
        std::vector<int> st = {u};
        while (!st.empty()) {
            int x = st.back();
            st.pop_back();
            if (op == 1) a[x] += val; else sum += a[x];
            for (int y : ch[x]) st.push_back(y);
        }
        return op == 1 ? 0 : sum;
    }
};

void fail(const char* msg, int q, uint32_t op, int32_t u, int32_t v, int64_t got, int64_t exp) {
    std::fprintf(stderr, "VERIFY_FAIL [%s] q=%d op=%u u=%d v=%d got=%lld exp=%lld\n",
                 msg, q, op, u, v, static_cast<long long>(got), static_cast<long long>(exp));
    std::exit(1);
}

void check_tree(const char* tag, size_t n, const std::vector<int32_t>& u_vec,
                const std::vector<int32_t>& v_vec, const std::vector<int64_t>& init_vec,
                int q_count, bench_rng::Xoshiro256ss& rng, bool use_brute, int64_t val_lim) {
    size_t m = n > 0 ? n - 1 : 0;
    int32_t* u_buf = m ? new int32_t[m] : nullptr;
    int32_t* v_buf = m ? new int32_t[m] : nullptr;
    int64_t* i_buf = n ? new int64_t[n] : nullptr;
    for (size_t i = 0; i < m; ++i) { u_buf[i] = u_vec[i]; v_buf[i] = v_vec[i]; }
    for (size_t i = 0; i < n; ++i) i_buf[i] = init_vec[i];

    auto* rctx = ref::create(n, u_buf, v_buf, i_buf);
    auto* cctx = cand::create(n, u_buf, v_buf, i_buf);
    BruteTree bt(n, u_buf, v_buf, i_buf);

    for (size_t i = 0; i < n; ++i) i_buf[i] = -777777777LL;
    for (size_t i = 0; i < m; ++i) { u_buf[i] = 0; v_buf[i] = 0; }
    delete[] u_buf; delete[] v_buf; delete[] i_buf;

    if (n > 0) {
        for (int q = 0; q < q_count; ++q) {
            uint32_t op = static_cast<uint32_t>(rng.bounded(4));
            int32_t a = static_cast<int32_t>(rng.bounded(n));
            int32_t b = static_cast<int32_t>(rng.bounded(n));
            int64_t val = (op <= 1) ? rng.range_i64(-val_lim, val_lim) : rng.range_i64(-val_lim, val_lim);
            int64_t r = ref::apply_op(rctx, op, a, b, val);
            int64_t c = cand::apply_op(cctx, op, a, b, val);
            if (use_brute) {
                int64_t e = bt.apply(op, a, b, val);
                if (r != e) fail("ref_vs_brute", q, op, a, b, r, e);
            }
            if (c != r) fail(tag, q, op, a, b, c, r);
        }
    }
    ref::destroy(rctx);
    cand::destroy(cctx);
}

std::pair<std::vector<int32_t>, std::vector<int32_t>> from_prufer(size_t n, const std::vector<int>& p) {
    std::vector<int> deg(n, 1);
    for (int x : p) deg[x]++;
    std::vector<int32_t> u, v;
    for (int x : p) {
        for (size_t i = 0; i < n; ++i) {
            if (deg[i] == 1) {
                u.push_back(static_cast<int32_t>(i));
                v.push_back(x);
                deg[i]--;
                deg[x]--;
                break;
            }
        }
    }
    int a = -1, b = -1;
    for (size_t i = 0; i < n; ++i) if (deg[i] == 1) (a == -1 ? a : b) = static_cast<int>(i);
    u.push_back(a); v.push_back(b);
    return {u, v};
}

}  // namespace

int main() {
    bench_rng::Xoshiro256ss rng(0x5e5e5e5e12345678ULL);

    // Layer 1: empty, single, pair, and all Prüfer trees for n=3,4,5
    check_tree("empty", 0, {}, {}, {}, 0, rng, true, 100);
    check_tree("single", 1, {}, {}, {123456789LL}, 40, rng, true, 1000000);
    check_tree("pair", 2, {0}, {1}, {-50, 75}, 40, rng, true, 1000000);
    for (size_t n = 3; n <= 5; ++n) {
        size_t total = 1;
        for (size_t i = 0; i + 2 < n; ++i) total *= n;
        for (size_t mask = 0; mask < total; ++mask) {
            size_t t = mask;
            std::vector<int> p(n - 2);
            for (size_t i = 0; i + 2 < n; ++i) { p[i] = static_cast<int>(t % n); t /= n; }
            auto [u, v] = from_prufer(n, p);
            std::vector<int64_t> init(n);
            for (size_t i = 0; i < n; ++i) init[i] = rng.range_i64(-1000, 1000);
            check_tree("prufer", n, u, v, init, 30, rng, true, 10000);
        }
    }

    // Layer 2: boundary sizes & shapes
    const size_t sizes[] = {0, 1, 2, 7, 8, 9, 15, 16, 17, 31, 32, 33, 63, 64, 65, 127, 128, 129};
    for (size_t n : sizes) {
        std::vector<int32_t> u(n > 0 ? n - 1 : 0), v(n > 0 ? n - 1 : 0);
        std::vector<int64_t> init(n);
        for (size_t i = 0; i < n; ++i) init[i] = rng.range_i64(-1000000000LL, 1000000000LL);
        for (size_t i = 1; i < n; ++i) { u[i - 1] = static_cast<int32_t>(i); v[i - 1] = static_cast<int32_t>(i - 1); }
        check_tree("boundary_bamboo", n, u, v, init, 80, rng, n <= 65, 1000000000LL);
    }

    // Bamboo N=10000 (safe under macOS 8MB ASan stack), Star, Binary, Caterpillar
    for (int shape = 0; shape < 4; ++shape) {
        size_t n = (shape == 0) ? 10000 : 2000;
        std::vector<int32_t> u(n - 1), v(n - 1);
        std::vector<int64_t> init(n);
        for (size_t i = 0; i < n; ++i) init[i] = rng.range_i64(-1000000LL, 1000000LL);
        for (size_t i = 1; i < n; ++i) {
            u[i - 1] = static_cast<int32_t>(i);
            if (shape == 0) v[i - 1] = static_cast<int32_t>(i - 1);
            else if (shape == 1) v[i - 1] = 0;
            else if (shape == 2) v[i - 1] = static_cast<int32_t>((i - 1) / 2);
            else v[i - 1] = static_cast<int32_t>(i % 2 == 0 ? i - 1 : i / 2);
        }
        check_tree("shape", n, u, v, init, 400, rng, false, 1000000000LL);
    }

    // Layer 3: stress 60 random trees (with vertex permutation)
    for (int tc = 0; tc < 60; ++tc) {
        size_t n = static_cast<size_t>(rng.range_i64(2, 600));
        std::vector<int32_t> u(n - 1), v(n - 1);
        std::vector<int64_t> init(n);
        for (size_t i = 0; i < n; ++i) init[i] = rng.range_i64(-1000000000000LL, 1000000000000LL);
        for (size_t i = 1; i < n; ++i) {
            size_t p = (tc % 3 == 0) ? rng.bounded(i) : (i - 1 - rng.bounded(std::min<size_t>(i, 4)));
            u[i - 1] = static_cast<int32_t>(i);
            v[i - 1] = static_cast<int32_t>(p);
        }
        check_tree("stress", n, u, v, init, 300, rng, false, 1000000000LL);
    }

    // Layer 4: A -> B -> A reuse check on exact heap buffers
    std::vector<int32_t> ua = {0, 1, 2, 0}, va = {1, 2, 3, 4};
    std::vector<int64_t> ia = {10, 20, 30, 40, 50};
    std::vector<int32_t> ub = {0, 0, 0, 1}, vb = {1, 2, 3, 4};
    std::vector<int64_t> ib = {-5, 100, -200, 7, 9};
    check_tree("reuse_A1", 5, ua, va, ia, 50, rng, true, 10000);
    check_tree("reuse_B", 5, ub, vb, ib, 50, rng, true, 10000);
    check_tree("reuse_A2", 5, ua, va, ia, 50, rng, true, 10000);

    std::printf("verify OK\n");
    return 0;
}
