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

struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed) : s(seed) {}
    uint64_t next() {
        uint64_t z = (s += 0x9e3779b97f4a7c15ULL);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        return z ^ (z >> 31);
    }
    int32_t range_i32(int32_t lo, int32_t hi) {
        return lo + static_cast<int32_t>(next() % static_cast<uint64_t>(hi - lo + 1));
    }
};

struct Instance {
    const char* name;
    size_t n;
    std::vector<int32_t> x, y;
    std::vector<uint8_t> ex, ey;
};

Instance make_sat_instance(const char* name, uint64_t seed, size_t n, size_t m) {
    Rng rng(seed);
    Instance inst{name, n, {}, {}, {}, {}};
    inst.x.reserve(m); inst.y.reserve(m);
    inst.ex.reserve(m); inst.ey.reserve(m);
    std::vector<uint8_t> sol(n);
    for (size_t i = 0; i < n; ++i) sol[i] = static_cast<uint8_t>(rng.next() & 1ULL);
    for (size_t i = 0; i < m; ++i) {
        int32_t a = rng.range_i32(0, static_cast<int32_t>(n - 1));
        int32_t b = rng.range_i32(0, static_cast<int32_t>(n - 1));
        uint8_t ea = static_cast<uint8_t>(rng.next() & 1ULL);
        uint8_t eb = static_cast<uint8_t>(rng.next() & 1ULL);
        if (sol[a] != ea && sol[b] != eb) {
            if (rng.next() & 1ULL) ea = sol[a];
            else eb = sol[b];
        }
        inst.x.push_back(a); inst.ex.push_back(ea);
        inst.y.push_back(b); inst.ey.push_back(eb);
    }
    return inst;
}

double median(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

template <typename Fn>
double bench_one(Fn fn, const Instance& inst, std::vector<uint8_t>& out, bool& sat_out) {
    // Warmup
    sat_out = fn(inst.n, inst.x.size(), inst.x.data(), inst.ex.data(), inst.y.data(), inst.ey.data(), out.data());
    asm volatile("" : : "r,m"(sat_out) : "memory");
    std::vector<double> samples;
    samples.reserve(5);
    for (int it = 0; it < 5; ++it) {
        auto t0 = std::chrono::steady_clock::now();
        bool r = fn(inst.n, inst.x.size(), inst.x.data(), inst.ex.data(), inst.y.data(), inst.ey.data(), out.data());
        auto t1 = std::chrono::steady_clock::now();
        asm volatile("" : : "r,m"(r) : "memory");
        sat_out = r;
        samples.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
    }
    return median(std::move(samples));
}

bool valid(const Instance& inst, bool sat, const std::vector<uint8_t>& ans) {
    if (!sat) return true;
    for (size_t i = 0; i < inst.n; ++i) if (ans[i] > 1) return false;
    for (size_t i = 0; i < inst.x.size(); ++i) {
        if (ans[inst.x[i]] != inst.ex[i] && ans[inst.y[i]] != inst.ey[i]) return false;
    }
    return true;
}

}  // namespace

int main() {
    std::vector<Instance> cases;
    cases.push_back(make_sat_instance("dev_sparse", 0x10101010ULL, 10000, 15000));
    cases.push_back(make_sat_instance("dev_dense", 0x20202020ULL, 6000, 30000));

    double ref_total = 0.0, cand_total = 0.0;
    for (const auto& inst : cases) {
        std::vector<uint8_t> r_ans(inst.n, 2), c_ans(inst.n, 2);
        bool r_sat = false, c_sat = false;
        double r_ms = bench_one(ref::solve_2sat, inst, r_ans, r_sat);
        double c_ms = bench_one(cand::solve_2sat, inst, c_ans, c_sat);
        if (r_sat != c_sat || !valid(inst, c_sat, c_ans)) {
            std::fprintf(stderr, "[FAIL] dev_bench validity mismatch on %s\n", inst.name);
            return 1;
        }
        std::printf("%-12s ref=%.3fms cand=%.3fms speedup=%.2fx\n", inst.name, r_ms, c_ms, r_ms / std::max(c_ms, 1e-6));
        ref_total += r_ms;
        cand_total += c_ms;
    }
    std::printf("TOTAL        ref=%.3fms cand=%.3fms speedup=%.2fx\n", ref_total, cand_total, ref_total / std::max(cand_total, 1e-6));
    return 0;
}
