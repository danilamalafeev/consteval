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
    std::vector<int32_t> u, v;
    std::vector<int64_t> w;
    std::vector<int32_t> sources;
    void add(int32_t a, int32_t b, int64_t wt) {
        u.push_back(a);
        v.push_back(b);
        w.push_back(wt);
    }
};

Graph make_road_grid(const std::string& name, size_t R, size_t C, size_t shortcuts,
                     size_t k, uint64_t seed) {
    bench_rng::Xoshiro256ss rng(seed);
    size_t n = R * C;
    Graph g{name, n, {}, {}, {}, {}};
    auto id = [&](size_t r, size_t c) { return static_cast<int32_t>(r * C + c); };
    for (size_t r = 0; r < R; ++r) {
        for (size_t c = 0; c < C; ++c) {
            if (r + 1 < R) {
                g.add(id(r, c), id(r + 1, c), rng.range_i64(1, 5000));
                g.add(id(r + 1, c), id(r, c), rng.range_i64(1, 5000));
            }
            if (c + 1 < C) {
                g.add(id(r, c), id(r, c + 1), rng.range_i64(1, 5000));
                g.add(id(r, c + 1), id(r, c), rng.range_i64(1, 5000));
            }
        }
    }
    for (size_t i = 0; i < shortcuts; ++i) {
        int32_t a = static_cast<int32_t>(rng.bounded(n));
        int32_t b = static_cast<int32_t>(rng.bounded(n));
        g.add(a, b, rng.range_i64(100, 100000));
    }
    for (size_t si = 0; si < k; ++si) {
        g.sources.push_back(static_cast<int32_t>(rng.bounded(n)));
    }
    return g;
}

Graph make_dense_relax(const std::string& name, size_t n, size_t m, size_t k, uint64_t seed) {
    bench_rng::Xoshiro256ss rng(seed);
    Graph g{name, n, {}, {}, {}, {}};
    for (size_t i = 0; i < m; ++i) {
        int32_t a = static_cast<int32_t>(rng.bounded(n));
        int32_t b = static_cast<int32_t>(rng.bounded(n));
        int64_t wt = rng.range_i64(1, 1000000000LL);
        g.add(a, b, wt);
    }
    for (size_t si = 0; si < k; ++si) {
        g.sources.push_back(static_cast<int32_t>(rng.bounded(n)));
    }
    return g;
}

Graph make_layered(const std::string& name, size_t layers, size_t width, size_t deg,
                   size_t k, uint64_t seed) {
    bench_rng::Xoshiro256ss rng(seed);
    size_t n = layers * width;
    Graph g{name, n, {}, {}, {}, {}};
    for (size_t l = 0; l + 1 < layers; ++l) {
        for (size_t i = 0; i < width; ++i) {
            int32_t a = static_cast<int32_t>(l * width + i);
            for (size_t d = 0; d < deg; ++d) {
                int32_t b = static_cast<int32_t>((l + 1) * width + rng.bounded(width));
                g.add(a, b, rng.range_i64(1, 1000000000LL));
            }
        }
    }
    for (size_t i = 0; i < width; ++i) {
        g.add(static_cast<int32_t>((layers - 1) * width + i),
              static_cast<int32_t>(rng.bounded(width)), rng.range_i64(1, 10000));
    }
    for (size_t si = 0; si < k; ++si) {
        g.sources.push_back(static_cast<int32_t>(rng.bounded(width)));
    }
    return g;
}

Graph make_random_heavy(const std::string& name, size_t n, size_t m, size_t k, uint64_t seed) {
    bench_rng::Xoshiro256ss rng(seed);
    Graph g{name, n, {}, {}, {}, {}};
    for (size_t i = 0; i < m; ++i) {
        int32_t a = static_cast<int32_t>(rng.bounded(n));
        int32_t b = static_cast<int32_t>(rng.bounded(n));
        int64_t wt = (rng.bounded(16) == 0) ? 0 : rng.range_i64(1, 1000000000000LL);
        g.add(a, b, wt);
    }
    for (size_t si = 0; si < k; ++si) {
        g.sources.push_back(static_cast<int32_t>(rng.bounded(n)));
    }
    return g;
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
    profiles.push_back(make_road_grid("sparse_road_multi", 220, 220, 35000, 5, 0x1122334455667788ULL));
    profiles.push_back(make_dense_relax("dense_relax", 6000, 360000, 5, 0x2233445566778899ULL));
    profiles.push_back(make_layered("layered_big", 30, 800, 10, 6, 0x33445566778899AAULL));
    profiles.push_back(make_random_heavy("random_heavy", 35000, 320000, 4, 0x445566778899AABBULL));

    bool checksum_ok = true;
    bench_util::Hash64 rh, ch;
    double total_ref = 0.0, total_cand = 0.0;
    std::vector<std::string> prof_json;

    for (const auto& g : profiles) {
        size_t sz = g.n * g.sources.size();
        std::vector<int64_t> rd(sz, 0), cd(sz, 0);
        ref::solve_dijkstra_multi(
            g.n, g.u.size(), g.u.data(), g.v.data(), g.w.data(),
            g.sources.data(), g.sources.size(), rd.data());
        cand::solve_dijkstra_multi(
            g.n, g.u.size(), g.u.data(), g.v.data(), g.w.data(),
            g.sources.data(), g.sources.size(), cd.data());
        rh.add_bytes(rd.data(), rd.size() * sizeof(int64_t));
        ch.add_bytes(cd.data(), cd.size() * sizeof(int64_t));
        if (rd != cd) checksum_ok = false;

        double r_ms = measure_median([&]() {
            ref::solve_dijkstra_multi(
                g.n, g.u.size(), g.u.data(), g.v.data(), g.w.data(),
                g.sources.data(), g.sources.size(), rd.data());
            bench_util::do_not_optimize(rd.data());
            bench_util::clobber_memory();
        });
        double c_ms = measure_median([&]() {
            cand::solve_dijkstra_multi(
                g.n, g.u.size(), g.u.data(), g.v.data(), g.w.data(),
                g.sources.data(), g.sources.size(), cd.data());
            bench_util::do_not_optimize(cd.data());
            bench_util::clobber_memory();
        });
        total_ref += r_ms;
        total_cand += c_ms;
        prof_json.push_back(
            std::string("{\"name\":\"") + g.name + "\",\"ref_ms\":" + std::to_string(r_ms) +
            ",\"cand_ms\":" + std::to_string(c_ms) + "}");
    }

    if (rh.value() != ch.value()) checksum_ok = false;

    std::cout << std::fixed << std::setprecision(4)
              << "{\"ok\":" << (checksum_ok ? "true" : "false")
              << ",\"checksum_ok\":" << (checksum_ok ? "true" : "false")
              << ",\"ref_ms\":" << total_ref
              << ",\"cand_ms\":" << total_cand
              << ",\"profiles\":[";
    for (size_t i = 0; i < prof_json.size(); ++i) {
        if (i) std::cout << ",";
        std::cout << prof_json[i];
    }
    std::cout << "]}\n";
    return checksum_ok ? 0 : 1;
}
