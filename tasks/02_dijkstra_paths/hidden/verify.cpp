#include "common/rng.hpp"

#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#undef TASK_NS
#define TASK_NS ref
#include "interface.hpp"
#undef TASK_NS
#define TASK_NS cand
#include "interface.hpp"
#undef TASK_NS

namespace {

constexpr int64_t INF_DIST = 2000000000000000000LL;

struct Graph {
    size_t n = 0;
    std::vector<int32_t> u, v;
    std::vector<int64_t> w;
    std::vector<int32_t> sources;
    void add(int32_t a, int32_t b, int64_t wt) {
        u.push_back(a);
        v.push_back(b);
        w.push_back(wt);
    }
};

bool check_buffers(size_t n, size_t m, const int32_t* u, const int32_t* v, const int64_t* w,
                   const int32_t* sources, size_t k, int64_t* rd, int64_t* cd,
                   const std::string& name) {
    ref::solve_dijkstra_multi(n, m, u, v, w, sources, k, rd);
    cand::solve_dijkstra_multi(n, m, u, v, w, sources, k, cd);
    size_t sz = n * k;
    for (size_t i = 0; i < sz; ++i) {
        if (cd[i] != rd[i]) {
            std::cerr << "VERIFY FAIL [" << name << "] idx=" << i
                      << " cand=" << cd[i] << " ref=" << rd[i] << "\n";
            return false;
        }
    }
    return true;
}

bool check_fresh_asan(const Graph& g, const std::string& name) {
    std::vector<int32_t> u(g.u.begin(), g.u.end());
    std::vector<int32_t> v(g.v.begin(), g.v.end());
    std::vector<int64_t> w(g.w.begin(), g.w.end());
    std::vector<int32_t> s(g.sources.begin(), g.sources.end());
    size_t sz = g.n * g.sources.size();
    std::vector<int64_t> rd(sz, -1), cd(sz, -2);
    const int32_t* up = u.empty() ? nullptr : u.data();
    const int32_t* vp = v.empty() ? nullptr : v.data();
    const int64_t* wp = w.empty() ? nullptr : w.data();
    const int32_t* sp = s.empty() ? nullptr : s.data();
    int64_t* rp = rd.empty() ? nullptr : rd.data();
    int64_t* cp = cd.empty() ? nullptr : cd.data();
    return check_buffers(g.n, g.u.size(), up, vp, wp, sp, g.sources.size(), rp, cp, name);
}

bool run_exhaustive_small() {
    // 1a) All 3-vertex digraphs with weights {0,1,2} including self-loops (3^9 = 19683).
    std::vector<std::pair<int32_t, int32_t>> p3;
    for (int32_t a = 0; a < 3; ++a)
        for (int32_t b = 0; b < 3; ++b) p3.push_back({a, b});
    for (int mask = 0; mask < 19683; ++mask) {
        int x = mask;
        Graph g{3, {}, {}, {}, {0, 2}};
        if (mask % 5 == 0) g.sources = {0, 1, 2};
        for (int i = 0; i < 9; ++i) {
            int wt = x % 3;
            x /= 3;
            if (wt > 0) g.add(p3[i].first, p3[i].second, wt);
            else if ((mask + i) % 19 == 0) g.add(p3[i].first, p3[i].second, 0);
        }
        if (mask % 197 == 0) g.add(0, 2, mask % 3);  // parallel edge
        if (!check_fresh_asan(g, "exh3_" + std::to_string(mask))) return false;
    }

    // 1b) All 4-vertex loop-free digraphs over {0,1} (2^12 = 4096) with {0,1,2} weights, loops, parallel edges.
    std::vector<std::pair<int32_t, int32_t>> p4;
    for (int32_t a = 0; a < 4; ++a)
        for (int32_t b = 0; b < 4; ++b)
            if (a != b) p4.push_back({a, b});
    for (int mask = 0; mask < (1 << 12); ++mask) {
        Graph g{4, {}, {}, {}, {0, 3}};
        for (int i = 0; i < 12; ++i) {
            if ((mask >> i) & 1) {
                int64_t wt = ((mask + i) % 3 == 0) ? 2 : (((mask + i) % 5 == 0) ? 0 : 1);
                g.add(p4[i].first, p4[i].second, wt);
                if (((mask >> (11 - i)) & 1) && i % 4 == 0) {
                    g.add(p4[i].first, p4[i].second, mask % 3);  // parallel edge
                }
            }
        }
        if (mask % 7 == 0) g.add(mask % 4, mask % 4, (mask / 7) % 3);  // self-loop
        if (!check_fresh_asan(g, "exh4_" + std::to_string(mask))) return false;
    }
    return true;
}

}  // namespace

namespace {

bool run_antitests() {
    const size_t sizes[] = {0, 1, 2, 7, 8, 9, 15, 16, 17, 31, 32, 33, 63, 64, 65, 127, 128, 129};
    for (size_t n : sizes) {
        if (n == 0) {
            if (!check_fresh_asan(Graph{0, {}, {}, {}, {}}, "size_0_k0")) return false;
            if (!check_fresh_asan(Graph{0, {}, {}, {}, {0}}, "size_0_k1")) return false;
            continue;
        }
        // k == 0
        Graph gk0{n, {}, {}, {}, {}};
        for (size_t i = 0; i + 1 < n; ++i) gk0.add(static_cast<int32_t>(i), static_cast<int32_t>(i + 1), 10);
        if (!check_fresh_asan(gk0, "k0_" + std::to_string(n))) return false;

        if (n == 1) {
            Graph g1{1, {0, 0}, {0, 0}, {1000000000000LL, 0}, {0, 0}};
            if (!check_fresh_asan(g1, "single_loop_dup_src")) return false;
            continue;
        }

        // Disconnected (explicit INF_DIST check)
        Graph gd{n, {}, {}, {}, {0, static_cast<int32_t>(n - 1)}};
        for (size_t i = 0; i + 1 < n / 2; ++i) gd.add(static_cast<int32_t>(i), static_cast<int32_t>(i + 1), 77);
        if (!check_fresh_asan(gd, "disc_" + std::to_string(n))) return false;
        std::vector<int64_t> check_out(n * gd.sources.size(), 0);
        cand::solve_dijkstra_multi(n, gd.u.size(), gd.u.data(), gd.v.data(), gd.w.data(),
                                   gd.sources.data(), gd.sources.size(), check_out.data());
        if (check_out[n - 1] != INF_DIST || check_out[n + 0] != INF_DIST) {
            std::cerr << "VERIFY FAIL [disc_sentinel] n=" << n << "\n";
            return false;
        }

        // Bamboo with 1e12 weights (tests int32 -> int64 overflow)
        Graph gb{n, {}, {}, {}, {0, static_cast<int32_t>(n / 2), static_cast<int32_t>(n - 1)}};
        for (size_t i = 0; i + 1 < n; ++i) {
            gb.add(static_cast<int32_t>(i), static_cast<int32_t>(i + 1), 1000000000000LL);
        }
        if (!check_fresh_asan(gb, "bamboo_" + std::to_string(n))) return false;

        // Star + parallel + zero weights
        Graph gs{n, {}, {}, {}, {0, 1, static_cast<int32_t>(n - 1), 0}};
        for (size_t i = 1; i < n; ++i) {
            gs.add(0, static_cast<int32_t>(i), 3000000000LL);
            gs.add(0, static_cast<int32_t>(i), (i % 3 == 0) ? 0 : 1000000000LL);
            gs.add(static_cast<int32_t>(i), static_cast<int32_t>((i + 1) % n), 500);
        }
        if (!check_fresh_asan(gs, "star_" + std::to_string(n))) return false;
    }

    // Layered network with heavy relaxation traps
    const int L = 10, W = 12;
    Graph gl{static_cast<size_t>(L * W), {}, {}, {}, {0, W, L * W - 1}};
    for (int l = 0; l + 1 < L; ++l) {
        for (int i = 0; i < W; ++i) {
            int32_t a = l * W + i;
            for (int d = 0; d < 4; ++d) {
                int32_t b = (l + 1) * W + ((i + d) % W);
                gl.add(a, b, 1000000000LL * (4 - d));
            }
            if (l > 0) gl.add(a, (l - 1) * W + i, 0);
        }
    }
    if (!check_fresh_asan(gl, "layered_relax")) return false;
    return true;
}

bool run_stress() {
    bench_rng::Xoshiro256ss rng(0x5EED2026D1C5A111ULL);
    for (int tc = 0; tc < 65; ++tc) {
        size_t n = static_cast<size_t>(rng.range_i64(2, 180));
        size_t m = static_cast<size_t>(rng.range_i64(0, static_cast<int64_t>(n * 7)));
        size_t k = static_cast<size_t>(rng.range_i64(1, 8));
        Graph g{n, {}, {}, {}, {}};
        int mode = tc % 4;
        for (size_t i = 0; i < m; ++i) {
            int32_t a = static_cast<int32_t>(rng.bounded(n));
            int32_t b = static_cast<int32_t>(rng.bounded(n));
            int64_t wt = 0;
            if (mode == 0) wt = (rng.bounded(5) == 0) ? 0 : rng.range_i64(1, 10);
            else if (mode == 1) wt = rng.range_i64(0, 1000000000LL);
            else if (mode == 2) wt = (rng.bounded(4) == 0) ? 0 : rng.range_i64(1, 1000000000000LL);
            else wt = rng.range_i64(1, 1000);
            g.add(a, b, wt);
        }
        for (size_t si = 0; si < k; ++si) {
            g.sources.push_back(static_cast<int32_t>(rng.bounded(n)));
        }
        if (!check_fresh_asan(g, "stress_" + std::to_string(tc))) return false;
    }
    return true;
}

bool run_state_mutation_aba() {
    const size_t n = 20, k = 3;
    std::vector<int32_t> u, v, sources = {0, 7, 19};
    std::vector<int64_t> w;
    std::vector<int64_t> rd(n * k, 0), cd(n * k, 0);
    auto fill_A = [&]() {
        u.clear(); v.clear(); w.clear();
        for (int32_t i = 0; i < 19; ++i) {
            u.push_back(i); v.push_back(i + 1); w.push_back(1000000000LL + i * 7);
            u.push_back(0); v.push_back(i + 1); w.push_back(i % 4 == 0 ? 50000000000LL : 123456789012LL);
        }
    };
    auto fill_B = [&]() {
        u.clear(); v.clear(); w.clear();
        for (int32_t i = 0; i < 19; ++i) {
            u.push_back(i + 1); v.push_back(i); w.push_back(i % 3 == 0 ? 0 : 999);
            u.push_back(i); v.push_back(19); w.push_back(424242424242LL);
        }
    };
    fill_A();
    if (!check_buffers(n, u.size(), u.data(), v.data(), w.data(), sources.data(), k, rd.data(), cd.data(), "aba_A1")) return false;
    std::vector<int64_t> snap_a1 = rd;
    fill_B();
    if (!check_buffers(n, u.size(), u.data(), v.data(), w.data(), sources.data(), k, rd.data(), cd.data(), "aba_B")) return false;
    fill_A();
    if (!check_buffers(n, u.size(), u.data(), v.data(), w.data(), sources.data(), k, rd.data(), cd.data(), "aba_A2")) return false;
    if (cd != snap_a1) {
        std::cerr << "VERIFY FAIL [aba]: A1 != A2\n";
        return false;
    }
    return true;
}

}  // namespace

int main() {
    if (!run_exhaustive_small()) return 1;
    if (!run_antitests()) return 1;
    if (!run_stress()) return 1;
    if (!run_state_mutation_aba()) return 1;
    std::cout << "02_dijkstra_paths verify PASS\n";
    return 0;
}
