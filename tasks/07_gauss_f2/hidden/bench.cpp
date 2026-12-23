#include <algorithm>
#include <bit>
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

static size_t calc_words(size_t m) { return (m + 63) / 64; }

static uint64_t tail_mask(size_t m) {
    size_t rem = m & 63;
    return rem == 0 ? ~0ULL : ((1ULL << rem) - 1ULL);
}

static bool check_valid(size_t n, size_t m, const uint64_t* a, size_t rw,
                        const uint8_t* b, int32_t rr, int32_t cr, const uint64_t* x) {
    if (cr != rr) return false;
    if (cr < 0 || m == 0) return true;
    uint64_t mask = tail_mask(m);
    if ((x[rw - 1] & ~mask) != 0) return false;
    for (size_t i = 0; i < n; ++i) {
        unsigned p = 0;
        const uint64_t* row = a + i * rw;
        for (size_t w = 0; w + 1 < rw; ++w) {
            p ^= static_cast<unsigned>(std::popcount(row[w] & x[w]) & 1);
        }
        p ^= static_cast<unsigned>(std::popcount((row[rw - 1] & mask) & x[rw - 1]) & 1);
        if (p != (b[i] & 1u)) return false;
    }
    return true;
}

struct Profile {
    const char* name;
    size_t n, m, rw;
    std::vector<uint64_t> a;
    std::vector<uint8_t> b;
    int32_t ref_rank = 0;
};

static Profile make_profile(const char* name, size_t n, size_t m, uint64_t seed, int mode) {
    Profile p;
    p.name = name;
    p.n = n;
    p.m = m;
    p.rw = calc_words(m);
    p.a.assign(n * p.rw, 0);
    p.b.assign(n, 0);
    bench_rng::Xoshiro256ss rng(seed);
    uint64_t mask = tail_mask(m);

    if (mode == 0) {
        // Dense full-rank-ish random
        for (auto& v : p.a) v = rng.next_u64();
    } else if (mode == 1) {
        // Rank-deficient (~65% rank) created by XOR-combining basis rows
        size_t base = (n * 65) / 100;
        for (size_t i = 0; i < base; ++i) {
            for (size_t w = 0; w < p.rw; ++w) p.a[i * p.rw + w] = rng.next_u64();
        }
        for (size_t i = base; i < n; ++i) {
            size_t r1 = static_cast<size_t>(rng.bounded(base));
            size_t r2 = static_cast<size_t>(rng.bounded(base));
            size_t r3 = static_cast<size_t>(rng.bounded(base));
            for (size_t w = 0; w < p.rw; ++w) {
                p.a[i * p.rw + w] = p.a[r1 * p.rw + w] ^ p.a[r2 * p.rw + w] ^ p.a[r3 * p.rw + w];
            }
        }
    } else {
        // Moderately dense (~25% ones)
        for (auto& v : p.a) v = rng.next_u64() & rng.next_u64();
    }

    std::vector<uint64_t> xt(p.rw, 0);
    for (size_t w = 0; w < p.rw; ++w) xt[w] = rng.next_u64();
    if (p.rw > 0) xt[p.rw - 1] &= mask;
    for (size_t i = 0; i < n; ++i) {
        unsigned par = 0;
        for (size_t w = 0; w + 1 < p.rw; ++w) par ^= std::popcount(p.a[i * p.rw + w] & xt[w]) & 1;
        par ^= std::popcount((p.a[i * p.rw + p.rw - 1] & mask) & xt[p.rw - 1]) & 1;
        p.b[i] = static_cast<uint8_t>(par);
    }
    return p;
}

}  // namespace

int main() {
    std::vector<Profile> profiles;
    profiles.push_back(make_profile("dense_2048x2048", 2048, 2048, 0x7001A1B2C3D4ULL, 0));
    profiles.push_back(make_profile("rankdef_2048x1983", 2048, 1983, 0x7002E5F60718ULL, 1));
    profiles.push_back(make_profile("rect_1920x2047", 1920, 2047, 0x70039A8B7C6DULL, 2));

    size_t max_rw = 0;
    for (const auto& p : profiles) max_rw = std::max(max_rw, p.rw);
    std::vector<uint64_t> rx(max_rw, 0), cx(max_rw, 0);

    bool ok = true;
    for (auto& p : profiles) {
        std::fill(rx.begin(), rx.end(), ~0ULL);
        std::fill(cx.begin(), cx.end(), ~0ULL);
        p.ref_rank = ref::solve_gauss_f2(p.n, p.m, p.a.data(), p.rw, p.b.data(), rx.data());
        int32_t cr = cand::solve_gauss_f2(p.n, p.m, p.a.data(), p.rw, p.b.data(), cx.data());
        if (!check_valid(p.n, p.m, p.a.data(), p.rw, p.b.data(), p.ref_rank, cr, cx.data())) {
            ok = false;
            break;
        }
    }
    if (!ok) {
        std::printf("{\"ok\":false,\"checksum_ok\":false,\"details\":\"check_valid failed\"}\n");
        return 1;
    }

    auto measure_profile = [&](auto fn, const Profile& p, int iters) -> double {
        std::vector<double> samples;
        samples.reserve(static_cast<size_t>(iters));
        // Warmup
        int32_t wr = fn(p.n, p.m, p.a.data(), p.rw, p.b.data(), cx.data());
        bench_util::do_not_optimize(wr);
        for (int it = 0; it < iters; ++it) {
            auto t0 = std::chrono::steady_clock::now();
            int32_t r = fn(p.n, p.m, p.a.data(), p.rw, p.b.data(), cx.data());
            bench_util::do_not_optimize(r);
            bench_util::do_not_optimize(cx[0]);
            bench_util::clobber_memory();
            auto t1 = std::chrono::steady_clock::now();
            samples.push_back(bench_util::elapsed_ms(t0, t1));
        }
        return bench_util::median_ms(samples);
    };

    double total_ref = 0.0, total_cand = 0.0;
    std::string prof_json = "{";
    for (size_t i = 0; i < profiles.size(); ++i) {
        double rm = measure_profile(ref::solve_gauss_f2, profiles[i], 5);
        double cm = measure_profile(cand::solve_gauss_f2, profiles[i], 5);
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
