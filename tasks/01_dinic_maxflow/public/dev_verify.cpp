#include <cassert>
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

struct SplitMix64 {
    uint64_t state;
    explicit SplitMix64(uint64_t seed) : state(seed) {}
    uint64_t next() {
        uint64_t z = (state += 0x9e3779b97f4a7c15ULL);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        return z ^ (z >> 31);
    }
    int64_t range_i64(int64_t lo, int64_t hi) {
        uint64_t span = static_cast<uint64_t>(hi - lo) + 1ULL;
        return lo + static_cast<int64_t>(next() % span);
    }
};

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

bool check_valid(const Graph& g, const std::string& name) {
    std::vector<uint8_t> rcut(g.n, 7);
    std::vector<uint8_t> ccut(g.n, 9);
    int64_t rf = ref::solve_maxflow_mincut(
        g.n, g.u.size(), g.s, g.t, g.u.data(), g.v.data(), g.cap.data(), rcut.data());
    int64_t cf = cand::solve_maxflow_mincut(
        g.n, g.u.size(), g.s, g.t, g.u.data(), g.v.data(), g.cap.data(), ccut.data());
    if (cf != rf) {
        std::cerr << "FAIL " << name << ": flow mismatch cand=" << cf << " ref=" << rf << "\n";
        return false;
    }
    if (g.n == 0) return true;
    if (g.s == g.t) {
        for (size_t i = 0; i < g.n; ++i) {
            uint8_t expected = (static_cast<int32_t>(i) == g.s) ? 1 : 0;
            if (ccut[i] != expected) {
                std::cerr << "FAIL " << name << ": s==t cut[" << i << "]=" << int(ccut[i]) << "\n";
                return false;
            }
        }
        return true;
    }
    for (size_t i = 0; i < g.n; ++i) {
        if (ccut[i] > 1) {
            std::cerr << "FAIL " << name << ": cut[" << i << "] not 0/1: " << int(ccut[i]) << "\n";
            return false;
        }
    }
    if (ccut[g.s] != 1 || ccut[g.t] != 0) {
        std::cerr << "FAIL " << name << ": bad endpoints cut[s]=" << int(ccut[g.s])
                  << " cut[t]=" << int(ccut[g.t]) << "\n";
        return false;
    }
    __int128 cut_sum = 0;
    for (size_t i = 0; i < g.u.size(); ++i) {
        if (g.cap[i] > 0 && ccut[g.u[i]] == 1 && ccut[g.v[i]] == 0) {
            cut_sum += g.cap[i];
        }
    }
    if (cut_sum != rf) {
        std::cerr << "FAIL " << name << ": cut capacity != flow\n";
        return false;
    }
    return true;
}

}  // namespace

int main() {
    // Empty and single-vertex cases
    if (!check_valid(Graph{0, 0, 0, {}, {}, {}}, "empty")) return 1;
    Graph g1{1, 0, 0, {}, {}, {}};
    g1.add(0, 0, 42);
    if (!check_valid(g1, "single_loop")) return 1;

    // Parallel edges, zero caps, disconnected, s==t
    Graph gp{4, 0, 3, {}, {}, {}};
    gp.add(0, 1, 10); gp.add(0, 1, 5); gp.add(1, 3, 12);
    gp.add(0, 2, 0);  gp.add(2, 3, 100); gp.add(1, 1, 9);
    if (!check_valid(gp, "parallel_zero_loop")) return 1;

    Graph gst{5, 2, 2, {}, {}, {}};
    gst.add(0, 2, 10); gst.add(2, 4, 7);
    if (!check_valid(gst, "s_eq_t")) return 1;

    // Big 64-bit capacities
    Graph gb{4, 0, 3, {}, {}, {}};
    gb.add(0, 1, 1000000000000LL); gb.add(0, 2, 1000000000000LL);
    gb.add(1, 3, 900000000000LL);  gb.add(2, 3, 800000000000LL);
    gb.add(1, 2, 500000000000LL);
    if (!check_valid(gb, "large_i64")) return 1;

    // Public-only seeded random tests (distinct from hidden seed)
    SplitMix64 rng(0xD1A1C001ULL);
    for (int tc = 0; tc < 30; ++tc) {
        size_t n = static_cast<size_t>(rng.range_i64(2, 40));
        int32_t s = static_cast<int32_t>(rng.range_i64(0, static_cast<int64_t>(n) - 1));
        int32_t t = static_cast<int32_t>(rng.range_i64(0, static_cast<int64_t>(n) - 1));
        size_t m = static_cast<size_t>(rng.range_i64(0, static_cast<int64_t>(n * 4)));
        Graph g{n, s, t, {}, {}, {}};
        for (size_t i = 0; i < m; ++i) {
            int32_t a = static_cast<int32_t>(rng.range_i64(0, static_cast<int64_t>(n) - 1));
            int32_t b = static_cast<int32_t>(rng.range_i64(0, static_cast<int64_t>(n) - 1));
            int64_t c = (rng.next() % 8 == 0) ? 0 : rng.range_i64(1, 100000);
            g.add(a, b, c);
        }
        if (!check_valid(g, "rand_" + std::to_string(tc))) return 1;
    }

    std::cout << "dev_verify PASS\n";
    return 0;
}
