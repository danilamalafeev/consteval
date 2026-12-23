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
    std::vector<int32_t> u, v;
    std::vector<int64_t> w;
    std::vector<int32_t> sources;
    void add(int32_t a, int32_t b, int64_t wt) {
        u.push_back(a);
        v.push_back(b);
        w.push_back(wt);
    }
};

Graph make_random(const std::string& name, size_t n, size_t m, size_t k, uint64_t seed) {
    SplitMix64 rng(seed);
    Graph g{name, n, {}, {}, {}, {}};
    for (size_t i = 0; i < m; ++i) {
        int32_t a = static_cast<int32_t>(rng.next() % n);
        int32_t b = static_cast<int32_t>(rng.next() % n);
        int64_t wt = rng.range_i64(0, 100000);
        g.add(a, b, wt);
    }
    for (size_t si = 0; si < k; ++si) {
        g.sources.push_back(static_cast<int32_t>(rng.next() % n));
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
    profiles.push_back(make_random("dev_sparse", 2000, 12000, 4, 0x30303ULL));
    profiles.push_back(make_random("dev_dense", 800, 16000, 2, 0x40404ULL));

    double total_ref = 0.0, total_cand = 0.0;
    for (const auto& g : profiles) {
        size_t sz = g.n * g.sources.size();
        std::vector<int64_t> rd(sz, 0), cd(sz, 0);
        ref::solve_dijkstra_multi(
            g.n, g.u.size(), g.u.data(), g.v.data(), g.w.data(),
            g.sources.data(), g.sources.size(), rd.data());
        cand::solve_dijkstra_multi(
            g.n, g.u.size(), g.u.data(), g.v.data(), g.w.data(),
            g.sources.data(), g.sources.size(), cd.data());
        if (rd != cd) {
            std::cerr << "DEV BENCH MISMATCH on " << g.name << "\n";
            return 1;
        }
        double r_ms = bench_median([&]() {
            ref::solve_dijkstra_multi(
                g.n, g.u.size(), g.u.data(), g.v.data(), g.w.data(),
                g.sources.data(), g.sources.size(), rd.data());
        });
        double c_ms = bench_median([&]() {
            cand::solve_dijkstra_multi(
                g.n, g.u.size(), g.u.data(), g.v.data(), g.w.data(),
                g.sources.data(), g.sources.size(), cd.data());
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
