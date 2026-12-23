#include "common/bench_util.hpp"
#include "common/rng.hpp"

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#define TASK_NS ref
#include "interface.hpp"
#undef TASK_NS

#define TASK_NS cand
#include "interface.hpp"
#undef TASK_NS

namespace {

struct Profile {
    const char* name;
    size_t n;
    size_t m;
    int reps;
};

template <class Fn>
double run_profile(const std::vector<int64_t>& a, const std::vector<int64_t>& b,
                   std::vector<int64_t>& out, int reps, Fn fn, uint64_t& chk) {
    fn(a.data(), a.size(), b.data(), b.size(), out.data());
    std::vector<double> samples;
    samples.reserve(7);
    uint64_t last_hash = 0;
    for (int r = 0; r < 7; ++r) {
        auto t0 = std::chrono::steady_clock::now();
        for (int k = 0; k < reps; ++k) {
            fn(a.data(), a.size(), b.data(), b.size(), out.data());
            bench_util::clobber_memory();
        }
        auto t1 = std::chrono::steady_clock::now();
        samples.push_back(bench_util::elapsed_ms(t0, t1));
    }
    bench_util::Hash64 h;
    for (int64_t x : out) h.add_i64(x);
    last_hash = h.value();
    chk = last_hash;
    return bench_util::median_ms(samples);
}

}  // namespace

int main() {
    bench_rng::Xoshiro256ss rng(0x66066606abcdef01ULL);
    const Profile profiles[] = {
        {"balanced_200k", 200000, 200000, 1},
        {"asym_120k_16k", 120000, 16000, 2},
    };

    double total_ref = 0.0;
    double total_cand = 0.0;
    bool all_ok = true;
    std::string prof_json = "[";

    for (size_t pi = 0; pi < 2; ++pi) {
        const auto& p = profiles[pi];
        std::vector<int64_t> a(p.n), b(p.m);
        for (auto& x : a) x = rng.range_i64(-1000000000000LL, 1000000000000LL);
        for (auto& x : b) x = rng.range_i64(-1000000000000LL, 1000000000000LL);
        size_t out_sz = p.n + p.m - 1;
        std::vector<int64_t> rout(out_sz, -1), cout(out_sz, -2);

        uint64_t rc = 0, cc = 0;
        double rm = run_profile(a, b, rout, p.reps, ref::ntt_convolve, rc);
        double cm = run_profile(a, b, cout, p.reps, cand::ntt_convolve, cc);
        bool ok = (rc == cc);
        if (ok) {
            for (size_t i = 0; i < out_sz; ++i) {
                if (cout[i] != rout[i] || cout[i] < 0 || cout[i] >= 998244353LL) {
                    ok = false;
                    break;
                }
            }
        }
        all_ok = all_ok && ok;
        total_ref += rm;
        total_cand += cm;
        if (pi > 0) prof_json += ",";
        char buf[160];
        std::snprintf(buf, sizeof(buf),
                      "{\"name\":\"%s\",\"ref_ms\":%.4f,\"cand_ms\":%.4f,\"ok\":%s}",
                      p.name, rm, cm, ok ? "true" : "false");
        prof_json += buf;
    }
    prof_json += "]";

    std::printf(
        "{\"ok\":%s,\"checksum_ok\":%s,\"ref_ms\":%.4f,\"cand_ms\":%.4f,"
        "\"profiles\":%s,\"details\":\"%s\"}\n",
        all_ok ? "true" : "false",
        all_ok ? "true" : "false",
        total_ref, total_cand,
        prof_json.c_str(),
        all_ok ? "" : "checksum mismatch");
    return 0;
}
