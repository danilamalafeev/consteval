#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "common/bench_util.hpp"
#include "common/rng.hpp"

#define TASK_NS ref
#include "interface.hpp"
#undef TASK_NS
#define TASK_NS cand
#include "interface.hpp"
#undef TASK_NS

namespace {

struct Profile {
    const char* name;
    uint32_t bits;
    size_t n;
    std::vector<int64_t> a, b;
    std::vector<int64_t> ref_or, ref_and;
};

static Profile make_profile(const char* name, uint32_t bits, int64_t lim, uint64_t seed) {
    Profile p;
    p.name = name;
    p.bits = bits;
    p.n = size_t{1} << bits;
    p.a.resize(p.n);
    p.b.resize(p.n);
    p.ref_or.resize(p.n);
    p.ref_and.resize(p.n);
    bench_rng::Xoshiro256ss rng(seed);
    for (size_t i = 0; i < p.n; ++i) {
        p.a[i] = rng.range_i64(-lim, lim);
        p.b[i] = rng.range_i64(-lim, lim);
    }
    return p;
}

}  // namespace

int main() {
    std::vector<Profile> profiles;
    profiles.push_back(make_profile("sos_19", 19, 1000, 0x8002E5F60718ULL));
    profiles.push_back(make_profile("sos_20", 20, 500, 0x80039A8B7C6DULL));

    size_t max_n = 0;
    for (const auto& p : profiles) max_n = std::max(max_n, p.n);
    std::vector<int64_t> cor(max_n), cand_(max_n);

    bool ok = true;
    for (auto& p : profiles) {
        ref::solve_sos_or_and_conv(p.bits, p.a.data(), p.b.data(), p.ref_or.data(), p.ref_and.data());
        cand::solve_sos_or_and_conv(p.bits, p.a.data(), p.b.data(), cor.data(), cand_.data());
        for (size_t i = 0; i < p.n; ++i) {
            if (cor[i] != p.ref_or[i] || cand_[i] != p.ref_and[i]) {
                ok = false;
                break;
            }
        }
        if (!ok) break;
    }
    if (!ok) {
        std::printf("{\"ok\":false,\"checksum_ok\":false,\"details\":\"exact output mismatch\"}\n");
        return 1;
    }

    auto measure_profile = [&](auto fn, const Profile& p, int iters) -> double {
        std::vector<double> samples;
        samples.reserve(static_cast<size_t>(iters));
        fn(p.bits, p.a.data(), p.b.data(), cor.data(), cand_.data());
        bench_util::do_not_optimize(cor[0]);
        bench_util::do_not_optimize(cand_[0]);
        for (int it = 0; it < iters; ++it) {
            auto t0 = std::chrono::steady_clock::now();
            fn(p.bits, p.a.data(), p.b.data(), cor.data(), cand_.data());
            bench_util::do_not_optimize(cor[p.n - 1]);
            bench_util::do_not_optimize(cand_[0]);
            bench_util::clobber_memory();
            auto t1 = std::chrono::steady_clock::now();
            samples.push_back(bench_util::elapsed_ms(t0, t1));
        }
        return bench_util::median_ms(samples);
    };

    double total_ref = 0.0, total_cand = 0.0;
    std::string prof_json = "{";
    for (size_t i = 0; i < profiles.size(); ++i) {
        double rm = measure_profile(ref::solve_sos_or_and_conv, profiles[i], 5);
        double cm = measure_profile(cand::solve_sos_or_and_conv, profiles[i], 5);
        total_ref += rm;
        total_cand += cm;
        if (i > 0) prof_json += ",";
        char buf[160];
        std::snprintf(buf, sizeof(buf), "\"%s\":{\"ref_ms\":%.4f,\"cand_ms\":%.4f}",
                      profiles[i].name, rm, cm);
        prof_json += buf;
    }
    prof_json += "}";

    std::printf("{\"ok\":true,\"checksum_ok\":true,\"ref_ms\":%.4f,\"cand_ms\":%.4f,\"profiles\":%s}\n",
                total_ref, total_cand, prof_json.c_str());
    return 0;
}
