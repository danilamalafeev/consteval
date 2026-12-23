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

struct Graph {
    size_t n = 0;
    int32_t s = 0;
    int32_t t = 0;
    std::vector<int32_t> u, v;
    std::vector<int64_t> cap;
    void add(int32_t a, int32_t b, int64_t c) {
        u.push_back(a);
        v.push_back(b);
        cap.push_back(c);
    }
};

bool check_buffers(size_t n, size_t m, int32_t s, int32_t t,
                   const int32_t* u, const int32_t* v, const int64_t* cap,
                   uint8_t* rcut, uint8_t* ccut, const std::string& name) {
    int64_t rf = ref::solve_maxflow_mincut(n, m, s, t, u, v, cap, rcut);
    int64_t cf = cand::solve_maxflow_mincut(n, m, s, t, u, v, cap, ccut);
    if (cf != rf) {
        std::cerr << "VERIFY FAIL [" << name << "]: flow cand=" << cf << " ref=" << rf << "\n";
        return false;
    }
    if (n == 0) return true;
    if (s == t) {
        for (size_t i = 0; i < n; ++i) {
            uint8_t exp = (static_cast<int32_t>(i) == s) ? 1 : 0;
            if (ccut[i] != exp) {
                std::cerr << "VERIFY FAIL [" << name << "]: s==t cut[" << i << "]=" << int(ccut[i]) << "\n";
                return false;
            }
        }
        return true;
    }
    for (size_t i = 0; i < n; ++i) {
        if (ccut[i] > 1) {
            std::cerr << "VERIFY FAIL [" << name << "]: cut[" << i << "]=" << int(ccut[i]) << " not in {0,1}\n";
            return false;
        }
    }
    if (ccut[s] != 1 || ccut[t] != 0) {
        std::cerr << "VERIFY FAIL [" << name << "]: cut[s]=" << int(ccut[s]) << " cut[t]=" << int(ccut[t]) << "\n";
        return false;
    }
    __int128 cut_cap = 0;
    for (size_t i = 0; i < m; ++i) {
        if (cap[i] > 0 && ccut[u[i]] == 1 && ccut[v[i]] == 0) {
            cut_cap += cap[i];
        }
    }
    if (cut_cap != rf) {
        std::cerr << "VERIFY FAIL [" << name << "]: cut_cap != ref_flow\n";
        return false;
    }
    return true;
}

bool check_fresh_asan(const Graph& g, const std::string& name) {
    // Allocate exact-sized fresh vectors per call for ASan OOB detection.
    std::vector<int32_t> u(g.u.begin(), g.u.end());
    std::vector<int32_t> v(g.v.begin(), g.v.end());
    std::vector<int64_t> cap(g.cap.begin(), g.cap.end());
    std::vector<uint8_t> rcut(g.n, 0xA5);
    std::vector<uint8_t> ccut(g.n, 0x5A);
    const int32_t* up = u.empty() ? nullptr : u.data();
    const int32_t* vp = v.empty() ? nullptr : v.data();
    const int64_t* cp = cap.empty() ? nullptr : cap.data();
    uint8_t* rp = rcut.empty() ? nullptr : rcut.data();
    uint8_t* ccp = ccut.empty() ? nullptr : ccut.data();
    return check_buffers(g.n, g.u.size(), g.s, g.t, up, vp, cp, rp, ccp, name);
}

bool run_exhaustive_small() {
    // 1a) Exhaustive all 3-vertex graphs with capacities {0,1,2} including self-loops (3^9 = 19683).
    std::vector<std::pair<int32_t, int32_t>> p3;
    for (int32_t a = 0; a < 3; ++a)
        for (int32_t b = 0; b < 3; ++b) p3.push_back({a, b});
    int code3[9]{};
    for (int mask = 0; mask < 19683; ++mask) {
        int x = mask;
        Graph g{3, 0, 2, {}, {}, {}};
        for (int i = 0; i < 9; ++i) {
            code3[i] = x % 3;
            x /= 3;
            if (code3[i] > 0) g.add(p3[i].first, p3[i].second, code3[i]);
            else if ((mask + i) % 17 == 0) g.add(p3[i].first, p3[i].second, 0);
        }
        if (mask % 251 == 0) g.add(0, 2, mask % 3);  // parallel edge
        if (mask % 331 == 0) { g.s = 1; g.t = 1; }
        if (!check_fresh_asan(g, "exh3_" + std::to_string(mask))) return false;
    }

    // 1b) Exhaustive all 4-vertex graphs without loops over {0,1} (2^12 = 4096),
    // plus systematic parallel edges & {0,1,2} weights & self-loops.
    std::vector<std::pair<int32_t, int32_t>> p4;
    for (int32_t a = 0; a < 4; ++a)
        for (int32_t b = 0; b < 4; ++b)
            if (a != b) p4.push_back({a, b});
    for (int mask = 0; mask < (1 << 12); ++mask) {
        Graph g{4, 0, 3, {}, {}, {}};
        for (int i = 0; i < 12; ++i) {
            if ((mask >> i) & 1) {
                int64_t c = ((mask + i) % 3 == 0) ? 2 : 1;
                g.add(p4[i].first, p4[i].second, c);
                if (((mask >> (11 - i)) & 1) && i % 4 == 0) {
                    g.add(p4[i].first, p4[i].second, (mask % 3));  // parallel + zero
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
            if (!check_fresh_asan(Graph{0, 0, 0, {}, {}, {}}, "size_0")) return false;
            continue;
        }
        // s == t
        Graph gst{n, static_cast<int32_t>(n / 2), static_cast<int32_t>(n / 2), {}, {}, {}};
        for (size_t i = 0; i + 1 < n; ++i) gst.add(static_cast<int32_t>(i), static_cast<int32_t>(i + 1), 100);
        if (!check_fresh_asan(gst, "st_eq_" + std::to_string(n))) return false;
        if (n == 1) {
            Graph g1{1, 0, 0, {}, {}, {}};
            g1.add(0, 0, 1000000000000LL);
            if (!check_fresh_asan(g1, "single_big_loop")) return false;
            continue;
        }
        // Disconnected
        Graph gd{n, 0, static_cast<int32_t>(n - 1), {}, {}, {}};
        for (size_t i = 0; i + 1 < n / 2; ++i) gd.add(static_cast<int32_t>(i), static_cast<int32_t>(i + 1), 50);
        if (!check_fresh_asan(gd, "disc_" + std::to_string(n))) return false;
        // Bamboo with > INT32_MAX capacity
        Graph gb{n, 0, static_cast<int32_t>(n - 1), {}, {}, {}};
        for (size_t i = 0; i + 1 < n; ++i) {
            int64_t c = (i % 2 == 0) ? 1000000000000LL : 500000000000LL;
            gb.add(static_cast<int32_t>(i), static_cast<int32_t>(i + 1), c);
        }
        if (!check_fresh_asan(gb, "bamboo_" + std::to_string(n))) return false;
        // Star + parallel edges + zero edges
        Graph gs{n, 0, static_cast<int32_t>(n - 1), {}, {}, {}};
        for (size_t i = 1; i + 1 < n; ++i) {
            gs.add(0, static_cast<int32_t>(i), 3000000000LL);
            gs.add(0, static_cast<int32_t>(i), 0);
            gs.add(static_cast<int32_t>(i), static_cast<int32_t>(n - 1), 2000000000LL);
        }
        gs.add(0, static_cast<int32_t>(n - 1), 1000000000000LL);
        if (!check_fresh_asan(gs, "star_ovf_" + std::to_string(n))) return false;
    }

    // Extreme int32 overflow -> int64 sum
    Graph go{5, 0, 4, {}, {}, {}};
    go.add(0, 1, 2147483647LL);
    go.add(0, 2, 2147483647LL);
    go.add(0, 3, 2147483647LL);
    go.add(1, 4, 2147483647LL);
    go.add(2, 4, 2147483647LL);
    go.add(3, 4, 2147483647LL);
    if (!check_fresh_asan(go, "i32_sum_overflow")) return false;

    // All-zero edges
    Graph gz{6, 0, 5, {}, {}, {}};
    for (int32_t i = 0; i < 6; ++i)
        for (int32_t j = 0; j < 6; ++j)
            gz.add(i, j, 0);
    if (!check_fresh_asan(gz, "all_zero")) return false;

    // Layered network with bottleneck + backward edges
    Graph gl{2 + 4 * 8, 0, 2 + 4 * 8 - 1, {}, {}, {}};
    for (int i = 0; i < 8; ++i) {
        gl.add(0, 1 + i, 1000000000LL);
        gl.add(1 + 3 * 8 + i, gl.t, 1000000000LL);
    }
    for (int l = 0; l < 3; ++l) {
        for (int i = 0; i < 8; ++i) {
            int32_t a = 1 + l * 8 + i;
            int32_t b = 1 + (l + 1) * 8 + i;
            int32_t c = 1 + (l + 1) * 8 + ((i + 1) % 8);
            gl.add(a, b, 100000000LL * (l == 1 ? 1 : 5));
            gl.add(a, c, 70000000LL);
            if (l > 0) gl.add(a, 1 + (l - 1) * 8 + ((i + 3) % 8), 25000000LL);
        }
    }
    if (!check_fresh_asan(gl, "layered_bottleneck")) return false;
    return true;
}

bool run_stress() {
    bench_rng::Xoshiro256ss rng(0x7A1B3C5D9E2F4163ULL);
    for (int tc = 0; tc < 65; ++tc) {
        size_t n = static_cast<size_t>(rng.range_i64(2, 160));
        int32_t s = static_cast<int32_t>(rng.bounded(n));
        int32_t t = static_cast<int32_t>(rng.bounded(n));
        size_t m = static_cast<size_t>(rng.range_i64(0, static_cast<int64_t>(n * 6)));
        Graph g{n, s, t, {}, {}, {}};
        int mode = tc % 4;
        for (size_t i = 0; i < m; ++i) {
            int32_t a = static_cast<int32_t>(rng.bounded(n));
            int32_t b = static_cast<int32_t>(rng.bounded(n));
            int64_t c = 0;
            if (mode == 0) c = (rng.bounded(6) == 0) ? 0 : rng.range_i64(1, 2);
            else if (mode == 1) c = rng.range_i64(0, 1000000000LL);
            else if (mode == 2) c = (rng.bounded(4) == 0) ? 0 : rng.range_i64(1, 1000000000000LL);
            else c = rng.range_i64(1, 50);
            g.add(a, b, c);
        }
        if (!check_fresh_asan(g, "stress_" + std::to_string(tc))) return false;
    }
    return true;
}

bool run_state_mutation_aba() {
    const size_t n = 16;
    std::vector<int32_t> u, v;
    std::vector<int64_t> cap;
    std::vector<uint8_t> rcut(n, 0), ccut(n, 0);
    auto fill_A = [&]() {
        u.clear(); v.clear(); cap.clear();
        for (int32_t i = 0; i < 15; ++i) {
            u.push_back(i); v.push_back(i + 1); cap.push_back(1000 + i * 10);
            u.push_back(0); v.push_back(i + 1); cap.push_back(i % 3 == 0 ? 500 : 0);
        }
    };
    auto fill_B = [&]() {
        u.clear(); v.clear(); cap.clear();
        for (int32_t i = 0; i < 15; ++i) {
            u.push_back(i + 1); v.push_back(i); cap.push_back(77);
            u.push_back(i); v.push_back(15); cap.push_back(i % 2 == 0 ? 3333333333LL : 1);
        }
    };
    fill_A();
    if (!check_buffers(n, u.size(), 0, 15, u.data(), v.data(), cap.data(), rcut.data(), ccut.data(), "aba_A1")) return false;
    int64_t f_a1 = ref::solve_maxflow_mincut(n, u.size(), 0, 15, u.data(), v.data(), cap.data(), rcut.data());
    fill_B();
    if (!check_buffers(n, u.size(), 0, 15, u.data(), v.data(), cap.data(), rcut.data(), ccut.data(), "aba_B")) return false;
    fill_A();
    if (!check_buffers(n, u.size(), 0, 15, u.data(), v.data(), cap.data(), rcut.data(), ccut.data(), "aba_A2")) return false;
    int64_t f_a2 = cand::solve_maxflow_mincut(n, u.size(), 0, 15, u.data(), v.data(), cap.data(), ccut.data());
    if (f_a1 != f_a2) {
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
    std::cout << "01_dinic_maxflow verify PASS\n";
    return 0;
}
