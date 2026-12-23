#include <algorithm>
#include <chrono>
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

Graph make_layered(const std::string& name, size_t layers, size_t width, uint64_t seed) {
    SplitMix64 rng(seed);
    size_t n = 2 + layers * width;
    Graph g{name, n, 0, static_cast<int32_t>(n - 1), {}, {}, {}};
    auto id = [&](size_t l, size_t i) { return static_cast<int32_t>(1 + l * width + i); };
    for (size_t i = 0; i < width; ++i) {
        g.add(0, id(0, i), rng.range_i64(50, 500));
        g.add(id(layers - 1, i), g.t, rng.range_i64(50, 500));
    }
    for (size_t l = 0; l + 1 < layers; ++l) {
        for (size_t i = 0; i < width; ++i) {
            for (int k = 0; k < 5; ++k) {
                size_t j = static_cast<size_t>(rng.next() % width);
                g.add(id(l, i), id(l + 1, j), rng.range_i64(1, 200));
            }
        }
    }
    return g;
}

Graph make_bipartite_unit(const std::string& name, size_t side, size_t deg, uint64_t seed) {
    SplitMix64 rng(seed);
    size_t n = 2 + 2 * side;
    Graph g{name, n, 0, static_cast<int32_t>(n - 1), {}, {}, {}};
    for (size_t i = 0; i < side; ++i) {
        g.add(0, static_cast<int32_t>(1 + i), 1);
        g.add(static_cast<int32_t>(1 + side + i), g.t, 1);
        for (size_t k = 0; k < deg; ++k) {
            int32_t j = static_cast<int32_t>(1 + side + (rng.next() % side));
            g.add(static_cast<int32_t>(1 + i), j, 1);
        }
    }
    return g;
}

template <class Fn>
double bench_median(Fn&& fn, int runs = 5) {
    fn();
    std::vector<double> samples;
    samples.reserve(runs);
    for (int i = 0; i < runs; ++i) {
        auto t0 = std::chrono::steady_clock::now();
        fn();
        auto t1 = std::chrono::steady_clock::now();
        samples.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
    }
    std::sort(samples.begin(), samples.end());
    return samples[samples.size() / 2];
}

}  // namespace

int main() {
    std::vector<Graph> profiles;
    profiles.push_back(make_layered("dev_layered_small", 20, 40, 0x10101ULL));
    profiles.push_back(make_bipartite_unit("dev_bip_unit", 1200, 8, 0x20202ULL));

    double total_ref = 0.0, total_cand = 0.0;
    for (const auto& g : profiles) {
        std::vector<uint8_t> rcut(g.n, 0), ccut(g.n, 0);
        int64_t rf = ref::solve_maxflow_mincut(
            g.n, g.u.size(), g.s, g.t, g.u.data(), g.v.data(), g.cap.data(), rcut.data());
        int64_t cf = cand::solve_maxflow_mincut(
            g.n, g.u.size(), g.s, g.t, g.u.data(), g.v.data(), g.cap.data(), ccut.data());
        if (cf != rf) {
            std::cerr << "DEV BENCH MISMATCH on " << g.name << "\n";
            return 1;
        }
        double r_ms = bench_median([&]() {
            volatile int64_t x = ref::solve_maxflow_mincut(
                g.n, g.u.size(), g.s, g.t, g.u.data(), g.v.data(), g.cap.data(), rcut.data());
            (void)x;
        });
        double c_ms = bench_median([&]() {
            volatile int64_t x = cand::solve_maxflow_mincut(
                g.n, g.u.size(), g.s, g.t, g.u.data(), g.v.data(), g.cap.data(), ccut.data());
            (void)x;
        });
        total_ref += r_ms;
        total_cand += c_ms;
        std::cout << std::fixed << std::setprecision(3) << g.name << ": ref=" << r_ms
                  << "ms cand=" << c_ms << "ms speedup=" << (r_ms / std::max(c_ms, 1e-6)) << "x\n";
    }
    std::cout << std::fixed << std::setprecision(3) << "TOTAL: ref=" << total_ref
              << "ms cand=" << total_cand
              << "ms speedup=" << (total_ref / std::max(total_cand, 1e-6)) << "x\n";
    return 0;
}
