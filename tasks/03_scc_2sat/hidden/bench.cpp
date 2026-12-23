#include "common/bench_util.hpp"
#include "common/rng.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

#define TASK_NS ref
#include "interface.hpp"
#undef TASK_NS

#define TASK_NS cand
#include "interface.hpp"
#undef TASK_NS

namespace {

struct Instance {
    const char* name;
    size_t n;
    std::vector<int32_t> x, y;
    std::vector<uint8_t> ex, ey;
    void add(int32_t a, uint8_t ea, int32_t b, uint8_t eb) {
        x.push_back(a); ex.push_back(ea);
        y.push_back(b); ey.push_back(eb);
    }
};

Instance make_planted(const char* name, uint64_t seed, size_t n, size_t m, bool force_unsat = false) {
    bench_rng::Xoshiro256ss rng(seed);
    Instance inst{name, n, {}, {}, {}, {}};
    inst.x.reserve(m + 2); inst.y.reserve(m + 2);
    inst.ex.reserve(m + 2); inst.ey.reserve(m + 2);
    std::vector<uint8_t> sol(n);
    for (size_t i = 0; i < n; ++i) sol[i] = static_cast<uint8_t>(rng.next_u64() & 1ULL);
    for (size_t i = 0; i < m; ++i) {
        int32_t a = static_cast<int32_t>(rng.bounded(n));
        int32_t b = static_cast<int32_t>(rng.bounded(n));
        uint8_t ea = static_cast<uint8_t>(rng.next_u64() & 1ULL);
        uint8_t eb = static_cast<uint8_t>(rng.next_u64() & 1ULL);
        if (sol[a] != ea && sol[b] != eb) {
            if (rng.next_u64() & 1ULL) ea = sol[a];
            else eb = sol[b];
        }
        inst.add(a, ea, b, eb);
    }
    if (force_unsat && n >= 2) {
        int32_t u = static_cast<int32_t>(n - 1);
        inst.add(u, 0, u, 0);
        inst.add(u, 1, u, 1);
    }
    return inst;
}

Instance make_clusters(const char* name, uint64_t seed, size_t num_clusters, size_t cluster_sz, size_t extra_edges) {
    bench_rng::Xoshiro256ss rng(seed);
    size_t n = num_clusters * cluster_sz;
    Instance inst{name, n, {}, {}, {}, {}};
    std::vector<uint8_t> sol(n);
    for (size_t i = 0; i < n; ++i) sol[i] = static_cast<uint8_t>(rng.next_u64() & 1ULL);
    // Intra-cluster equivalence cycles -> big SCCs
    for (size_t c = 0; c < num_clusters; ++c) {
        size_t base = c * cluster_sz;
        for (size_t i = 0; i < cluster_sz; ++i) {
            int32_t a = static_cast<int32_t>(base + i);
            int32_t b = static_cast<int32_t>(base + (i + 1) % cluster_sz);
            inst.add(a, sol[a], b, static_cast<uint8_t>(sol[b] ^ 1));
            inst.add(a, static_cast<uint8_t>(sol[a] ^ 1), b, sol[b]);
        }
    }
    // Cross-cluster implications forward in DAG order
    for (size_t i = 0; i < extra_edges; ++i) {
        size_t c1 = static_cast<size_t>(rng.bounded(num_clusters));
        size_t c2 = static_cast<size_t>(rng.bounded(num_clusters));
        if (c1 > c2) std::swap(c1, c2);
        int32_t a = static_cast<int32_t>(c1 * cluster_sz + rng.bounded(cluster_sz));
        int32_t b = static_cast<int32_t>(c2 * cluster_sz + rng.bounded(cluster_sz));
        uint8_t ea = static_cast<uint8_t>(rng.next_u64() & 1ULL);
        uint8_t eb = static_cast<uint8_t>(rng.next_u64() & 1ULL);
        if (sol[a] != ea && sol[b] != eb) ea = sol[a];
        inst.add(a, ea, b, eb);
    }
    return inst;
}

bool check_valid(const Instance& inst, bool ref_sat, bool cand_sat, const std::vector<uint8_t>& ans) {
    if (cand_sat != ref_sat) return false;
    if (!cand_sat) return true;
    for (size_t i = 0; i < inst.n; ++i) if (ans[i] > 1) return false;
    for (size_t i = 0; i < inst.x.size(); ++i) {
        if (ans[inst.x[i]] != inst.ex[i] && ans[inst.y[i]] != inst.ey[i]) return false;
    }
    return true;
}

template <typename Fn>
double run_bench(Fn fn, const Instance& inst, std::vector<uint8_t>& out, bool& sat_out) {
    sat_out = fn(inst.n, inst.x.size(), inst.x.data(), inst.ex.data(), inst.y.data(), inst.ey.data(), out.data());
    bench_util::do_not_optimize(sat_out);
    std::vector<double> samples;
    samples.reserve(7);
    for (int it = 0; it < 7; ++it) {
        auto t0 = std::chrono::steady_clock::now();
        bool r = fn(inst.n, inst.x.size(), inst.x.data(), inst.ex.data(), inst.y.data(), inst.ey.data(), out.data());
        auto t1 = std::chrono::steady_clock::now();
        bench_util::do_not_optimize(r);
        bench_util::clobber_memory();
        sat_out = r;
        samples.push_back(bench_util::elapsed_ms(t0, t1));
    }
    return bench_util::median_ms(std::move(samples));
}

}  // namespace

int main() {
    std::vector<Instance> profiles;
    profiles.push_back(make_planted("sparse_sat", 0x33A1B2C3D4E5F601ULL, 100000, 150000));
    profiles.push_back(make_planted("dense_sat", 0x33A1B2C3D4E5F602ULL, 60000, 500000));
    profiles.push_back(make_clusters("scc_clusters", 0x33A1B2C3D4E5F603ULL, 1200, 64, 300000));
    profiles.push_back(make_planted("unsat_late", 0x33A1B2C3D4E5F604ULL, 90000, 270000, true));

    double ref_total = 0.0, cand_total = 0.0;
    bool all_ok = true;
    std::printf("{");
    std::printf("\"profiles\":[");
    for (size_t i = 0; i < profiles.size(); ++i) {
        const auto& inst = profiles[i];
        std::vector<uint8_t> r_ans(inst.n, 2), c_ans(inst.n, 2);
        bool r_sat = false, c_sat = false;
        double r_ms = run_bench(ref::solve_2sat, inst, r_ans, r_sat);
        double c_ms = run_bench(cand::solve_2sat, inst, c_ans, c_sat);
        bool ok = check_valid(inst, r_sat, r_sat, r_ans) && check_valid(inst, r_sat, c_sat, c_ans);
        if (!ok) all_ok = false;
        ref_total += r_ms;
        cand_total += c_ms;
        if (i) std::printf(",");
        std::printf("{\"name\":\"%s\",\"ref_ms\":%.4f,\"cand_ms\":%.4f,\"ok\":%s}",
                    inst.name, r_ms, c_ms, ok ? "true" : "false");
    }
    std::printf("],\"ok\":%s,\"checksum_ok\":%s,\"ref_ms\":%.4f,\"cand_ms\":%.4f}\n",
                all_ok ? "true" : "false", all_ok ? "true" : "false", ref_total, cand_total);
    return all_ok ? 0 : 1;
}
