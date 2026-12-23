#include "common/bench_util.hpp"
#include "common/rng.hpp"

#include <algorithm>
#include <cstdint>
#include <iomanip>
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
    std::string name;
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

Graph make_layered(const std::string& name, size_t layers, size_t width, size_t deg, uint64_t seed) {
    bench_rng::Xoshiro256ss rng(seed);
    size_t n = 2 + layers * width;
    Graph g{name, n, 0, static_cast<int32_t>(n - 1), {}, {}, {}};
    auto id = [&](size_t l, size_t i) { return static_cast<int32_t>(1 + l * width + i); };
    for (size_t i = 0; i < width; ++i) {
        g.add(0, id(0, i), rng.range_i64(500, 5000));
        g.add(id(layers - 1, i), g.t, rng.range_i64(500, 5000));
    }
    for (size_t l = 0; l + 1 < layers; ++l) {
        for (size_t i = 0; i < width; ++i) {
            for (size_t k = 0; k < deg; ++k) {
                size_t j = static_cast<size_t>(rng.bounded(width));
                g.add(id(l, i), id(l + 1, j), rng.range_i64(10, 1000));
            }
        }
    }
    return g;
}

Graph make_bipartite_unit(const std::string& name, size_t side, size_t deg, uint64_t seed) {
    bench_rng::Xoshiro256ss rng(seed);
    size_t n = 2 + 2 * side;
    Graph g{name, n, 0, static_cast<int32_t>(n - 1), {}, {}, {}};
    for (size_t i = 0; i < side; ++i) {
        g.add(0, static_cast<int32_t>(1 + i), 1);
        g.add(static_cast<int32_t>(1 + side + i), g.t, 1);
        for (size_t k = 0; k < deg; ++k) {
            int32_t j = static_cast<int32_t>(1 + side + rng.bounded(side));
            g.add(static_cast<int32_t>(1 + i), j, 1);
        }
    }
    return g;
}

Graph make_grid(const std::string& name, size_t R, size_t C, uint64_t seed) {
    bench_rng::Xoshiro256ss rng(seed);
    size_t n = R * C;
    Graph g{name, n, 0, static_cast<int32_t>(n - 1), {}, {}, {}};
    auto id = [&](size_t r, size_t c) { return static_cast<int32_t>(r * C + c); };
    for (size_t r = 0; r < R; ++r) {
        for (size_t c = 0; c < C; ++c) {
            if (r + 1 < R) {
                g.add(id(r, c), id(r + 1, c), rng.range_i64(1, 500));
                g.add(id(r + 1, c), id(r, c), rng.range_i64(1, 200));
            }
            if (c + 1 < C) {
                g.add(id(r, c), id(r, c + 1), rng.range_i64(1, 500));
                g.add(id(r, c + 1), id(r, c), rng.range_i64(1, 200));
            }
        }
    }
    return g;
}

Graph make_random_mixed(const std::string& name, size_t n, size_t m, uint64_t seed) {
    bench_rng::Xoshiro256ss rng(seed);
    Graph g{name, n, 0, static_cast<int32_t>(n - 1), {}, {}, {}};
    for (size_t i = 0; i < m; ++i) {
        int32_t a = static_cast<int32_t>(rng.bounded(n));
        int32_t b = static_cast<int32_t>(rng.bounded(n));
        int64_t c = (rng.bounded(12) == 0) ? 0 : rng.range_i64(1, 1000000000LL);
        g.add(a, b, c);
    }
    return g;
}

bool check_valid(const Graph& g, int64_t rf, int64_t cf, const std::vector<uint8_t>& ccut) {
    if (cf != rf) return false;
    if (g.n == 0) return true;
    if (g.s == g.t) {
        for (size_t i = 0; i < g.n; ++i)
            if (ccut[i] != (static_cast<int32_t>(i) == g.s ? 1 : 0)) return false;
        return true;
    }
    if (ccut[g.s] != 1 || ccut[g.t] != 0) return false;
    __int128 sum = 0;
    for (size_t i = 0; i < g.u.size(); ++i) {
        if (ccut[g.u[i]] > 1 || ccut[g.v[i]] > 1) return false;
        if (g.cap[i] > 0 && ccut[g.u[i]] == 1 && ccut[g.v[i]] == 0) sum += g.cap[i];
    }
    return sum == rf;
}

template <class Fn>
double measure_median(Fn&& fn, int runs = 7) {
    fn();  // 1 warmup
    std::vector<double> samples;
    samples.reserve(runs);
    for (int i = 0; i < runs; ++i) {
        auto t0 = std::chrono::steady_clock::now();
        fn();
        auto t1 = std::chrono::steady_clock::now();
        samples.push_back(bench_util::elapsed_ms(t0, t1));
    }
    return bench_util::median_ms(std::move(samples));
}

}  // namespace

int main() {
    std::vector<Graph> profiles;
    profiles.push_back(make_layered("layered_dense", 50, 180, 14, 0x91A2B3C4D5E6F701ULL));
    profiles.push_back(make_bipartite_unit("bipartite_unit", 25000, 16, 0x82B3C4D5E6F70812ULL));
    profiles.push_back(make_grid("grid_cut", 300, 300, 0x73C4D5E6F7081923ULL));
    profiles.push_back(make_random_mixed("random_mixed", 6000, 120000, 0x64D5E6F708192A34ULL));

    bool ok = true;
    bench_util::Hash64 rh, ch;
    double total_ref = 0.0, total_cand = 0.0;
    std::vector<std::string> prof_json;

    for (const auto& g : profiles) {
        std::vector<uint8_t> rcut(g.n, 0), ccut(g.n, 0);
        int64_t rf = ref::solve_maxflow_mincut(
            g.n, g.u.size(), g.s, g.t, g.u.data(), g.v.data(), g.cap.data(), rcut.data());
        int64_t cf = cand::solve_maxflow_mincut(
            g.n, g.u.size(), g.s, g.t, g.u.data(), g.v.data(), g.cap.data(), ccut.data());
        rh.add_i64(rf);
        rh.add_bytes(rcut.data(), rcut.size());
        ch.add_i64(cf);
        ch.add_bytes(ccut.data(), ccut.size());
        if (!check_valid(g, rf, cf, ccut)) {
            ok = false;
        }
        double r_ms = measure_median([&]() {
            int64_t x = ref::solve_maxflow_mincut(
                g.n, g.u.size(), g.s, g.t, g.u.data(), g.v.data(), g.cap.data(), rcut.data());
            bench_util::do_not_optimize(x);
            bench_util::do_not_optimize(rcut.data());
            bench_util::clobber_memory();
        });
        double c_ms = measure_median([&]() {
            int64_t x = cand::solve_maxflow_mincut(
                g.n, g.u.size(), g.s, g.t, g.u.data(), g.v.data(), g.cap.data(), ccut.data());
            bench_util::do_not_optimize(x);
            bench_util::do_not_optimize(ccut.data());
            bench_util::clobber_memory();
        });
        total_ref += r_ms;
        total_cand += c_ms;
        prof_json.push_back(
            std::string("{\"name\":\"") + g.name + "\",\"ref_ms\":" + std::to_string(r_ms) +
            ",\"cand_ms\":" + std::to_string(c_ms) + "}");
    }

    // Note: any valid min-cut is accepted, so checksum_ok checks valid flow+cut invariant
    // (hash mismatch is only flagged if ref != cand flow or invalid cut).
    (void)rh;
    (void)ch;
    std::cout << std::fixed << std::setprecision(4)
              << "{\"ok\":" << (ok ? "true" : "false")
              << ",\"checksum_ok\":" << (ok ? "true" : "false")
              << ",\"ref_ms\":" << total_ref
              << ",\"cand_ms\":" << total_cand
              << ",\"profiles\":[";
    for (size_t i = 0; i < prof_json.size(); ++i) {
        if (i) std::cout << ",";
        std::cout << prof_json[i];
    }
    std::cout << "]}\n";
    return ok ? 0 : 1;
}
