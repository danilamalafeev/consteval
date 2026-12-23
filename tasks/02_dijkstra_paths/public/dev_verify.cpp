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
    std::vector<int32_t> u, v;
    std::vector<int64_t> w;
    std::vector<int32_t> sources;
    void add(int32_t a, int32_t b, int64_t wt) {
        u.push_back(a);
        v.push_back(b);
        w.push_back(wt);
    }
};

bool check_case(const Graph& g, const std::string& name) {
    size_t sz = g.n * g.sources.size();
    std::vector<int64_t> rd(sz, -1), cd(sz, -2);
    ref::solve_dijkstra_multi(
        g.n, g.u.size(), g.u.data(), g.v.data(), g.w.data(),
        g.sources.data(), g.sources.size(), rd.data());
    cand::solve_dijkstra_multi(
        g.n, g.u.size(), g.u.data(), g.v.data(), g.w.data(),
        g.sources.data(), g.sources.size(), cd.data());
    for (size_t i = 0; i < sz; ++i) {
        if (cd[i] != rd[i]) {
            std::cerr << "FAIL " << name << " idx=" << i
                      << " cand=" << cd[i] << " ref=" << rd[i] << "\n";
            return false;
        }
    }
    return true;
}

}  // namespace

int main() {
    if (!check_case(Graph{0, {}, {}, {}, {}}, "empty_n")) return 1;
    if (!check_case(Graph{5, {0, 1}, {1, 2}, {3, 4}, {}}, "empty_k")) return 1;

    Graph g1{1, {0}, {0}, {7}, {0}};
    if (!check_case(g1, "single_loop")) return 1;

    // Parallel edges, zero weights, unreachable, self-loops
    Graph gp{5, {}, {}, {}, {0, 3, 4}};
    gp.add(0, 1, 10); gp.add(0, 1, 2); gp.add(1, 2, 0);
    gp.add(2, 2, 0);  gp.add(2, 3, 1000000000000LL);
    gp.add(0, 3, 500000000000LL);
    if (!check_case(gp, "parallel_zero_big")) return 1;

    // Check explicit INF sentinel on unreachable node 4
    std::vector<int64_t> out(gp.n * gp.sources.size(), 0);
    cand::solve_dijkstra_multi(gp.n, gp.u.size(), gp.u.data(), gp.v.data(), gp.w.data(),
                               gp.sources.data(), gp.sources.size(), out.data());
    if (out[4] != INF_DIST || out[0] != 0 || out[3] != 500000000000LL) {
        std::cerr << "FAIL explicit sentinel check\n";
        return 1;
    }

    // Public-only seeded random tests (distinct from hidden seed)
    SplitMix64 rng(0xD11C5714ULL);
    for (int tc = 0; tc < 30; ++tc) {
        size_t n = static_cast<size_t>(rng.range_i64(2, 50));
        size_t m = static_cast<size_t>(rng.range_i64(0, static_cast<int64_t>(n * 5)));
        size_t k = static_cast<size_t>(rng.range_i64(1, 6));
        Graph g{n, {}, {}, {}, {}};
        for (size_t i = 0; i < m; ++i) {
            int32_t a = static_cast<int32_t>(rng.range_i64(0, static_cast<int64_t>(n) - 1));
            int32_t b = static_cast<int32_t>(rng.range_i64(0, static_cast<int64_t>(n) - 1));
            int64_t wt = (rng.next() % 8 == 0) ? 0 : rng.range_i64(1, 1000000);
            g.add(a, b, wt);
        }
        for (size_t si = 0; si < k; ++si) {
            g.sources.push_back(static_cast<int32_t>(rng.range_i64(0, static_cast<int64_t>(n) - 1)));
        }
        if (!check_case(g, "rand_" + std::to_string(tc))) return 1;
    }

    std::cout << "dev_verify PASS\n";
    return 0;
}
