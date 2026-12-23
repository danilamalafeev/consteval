#define CONST_EVAL_TRACK_MEM
#include "common/bench_util.hpp"
#include "common/rng.hpp"

#include <algorithm>
#include <chrono>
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
    std::string s;
    std::vector<uint32_t> seeds;
    int64_t mem_limit = 0;
};

Profile make_profile(const char* name, uint64_t seed, size_t n, int mode,
                     size_t num_queries) {
    bench_rng::Xoshiro256ss rng(seed);
    Profile p;
    p.name = name;
    p.s.resize(n);
    for (size_t i = 0; i < n; ++i) {
        if (mode == 0) {
            p.s[i] = static_cast<char>('a' + rng.bounded(2));
        } else if (mode == 1) {
            p.s[i] = static_cast<char>('a' + rng.bounded(3));
        } else if (mode == 2) {
            p.s[i] = static_cast<char>('a' + rng.bounded(26));
        } else {
            p.s[i] = (__builtin_popcountll(i) & 1) ? 'b' : 'a';
        }
    }
    p.seeds.resize(num_queries * 4);
    for (auto& x : p.seeds) x = static_cast<uint32_t>(rng.next_u64());
    // Ref uses SuffixArray with 2D sparse table (~100-108 B/n peak); >=1.5x headroom.
    p.mem_limit = static_cast<int64_t>(164ULL * n + 65536ULL);
    return p;
}

struct RunStats {
    double build_ms = 0.0;
    double query_ms = 0.0;
    int64_t peak_bytes = 0;
    int64_t leak_bytes = 0;
    uint64_t hash = 0;
};

template <class Ctx, class CreateFn, class LcpFn, class CmpFn, class DestroyFn>
RunStats run_profile(const Profile& p, CreateFn create_fn, LcpFn lcp_fn,
                     CmpFn cmp_fn, DestroyFn destroy_fn) {
    RunStats st;
    size_t n = p.s.size();
    int32_t ni = static_cast<int32_t>(n);
    std::vector<int32_t> sa(n), lcp(n);
    std::vector<double> b_ms, q_ms;
    b_ms.reserve(5);
    q_ms.reserve(7);

    // Warmup
    {
        Ctx* w = create_fn(p.s.data(), n, sa.data(), lcp.data());
        int32_t r = lcp_fn(w, 0, ni / 2);
        bench_util::do_not_optimize(r);
        destroy_fn(w);
    }

    int64_t peak = 0;
    int64_t leak = 0;
    for (int it = 0; it < 5; ++it) {
        bench_util::mem_start();
        auto t0 = std::chrono::steady_clock::now();
        Ctx* ctx = create_fn(p.s.data(), n, sa.data(), lcp.data());
        bench_util::do_not_optimize(ctx);
        bench_util::do_not_optimize(sa.data());
        destroy_fn(ctx);
        auto t1 = std::chrono::steady_clock::now();
        bench_util::mem_stop();
        peak = std::max(peak, bench_util::g_mem_peak);
        if (bench_util::g_mem_current != 0) leak = bench_util::g_mem_current;
        b_ms.push_back(bench_util::elapsed_ms(t0, t1));
    }

    bench_util::mem_start();
    Ctx* ctx = create_fn(p.s.data(), n, sa.data(), lcp.data());
    peak = std::max(peak, bench_util::g_mem_peak);

    bench_util::Hash64 base_h;
    base_h.add_bytes(sa.data(), n * sizeof(int32_t));
    base_h.add_bytes(lcp.data(), n * sizeof(int32_t));

    bench_util::Hash64 final_h;
    for (int it = 0; it < 7; ++it) {
        int32_t last_ans = 1;
        uint64_t acc = base_h.value();
        auto t0 = std::chrono::steady_clock::now();
        for (size_t q = 0; q + 3 < p.seeds.size(); q += 4) {
            uint32_t u = static_cast<uint32_t>(last_ans);
            int32_t i = static_cast<int32_t>((p.seeds[q] ^ u) % ni);
            int32_t j = static_cast<int32_t>((p.seeds[q + 1] + u * 2654435761U) % ni);
            int32_t r = lcp_fn(ctx, i, j);
            int32_t l1 = static_cast<int32_t>((p.seeds[q + 2] ^ static_cast<uint32_t>(r)) % ni);
            int32_t max1 = std::min(ni - l1, 128);
            int32_t len1 = 1 + static_cast<int32_t>((p.seeds[q + 3] ^ u) % max1);
            int32_t l2 = static_cast<int32_t>((i + r) % ni);
            int32_t max2 = std::min(ni - l2, 128);
            int32_t len2 = 1 + static_cast<int32_t>(((p.seeds[q] >> 7) + r) % max2);
            int32_t c = cmp_fn(ctx, l1, l1 + len1 - 1, l2, l2 + len2 - 1);
            last_ans = r + (c + 2) * 31;
            acc = acc * 0x9e3779b97f4a7c15ULL + static_cast<uint64_t>(last_ans);
        }
        auto t1 = std::chrono::steady_clock::now();
        bench_util::do_not_optimize(acc);
        if (it == 0) {
            final_h = base_h;
            final_h.add(acc);
        }
        q_ms.push_back(bench_util::elapsed_ms(t0, t1));
    }
    destroy_fn(ctx);
    bench_util::mem_stop();
    peak = std::max(peak, bench_util::g_mem_peak);
    if (bench_util::g_mem_current != 0) leak = bench_util::g_mem_current;

    st.build_ms = bench_util::median_ms(std::move(b_ms));
    st.query_ms = bench_util::median_ms(std::move(q_ms));
    st.peak_bytes = peak;
    st.leak_bytes = leak;
    st.hash = final_h.value();
    return st;
}

}  // namespace

int main() {
    std::vector<Profile> profiles;
    profiles.push_back(make_profile("binary_200k", 0x10B1ULL, 200000, 0, 500000));
    profiles.push_back(make_profile("ternary_200k", 0x10B2ULL, 200000, 1, 500000));
    profiles.push_back(make_profile("alpha26_250k", 0x10B3ULL, 250000, 2, 500000));

    double ref_b = 0, ref_q = 0, cand_b = 0, cand_q = 0;
    int64_t max_cand_peak = 0, max_ref_peak = 0, max_limit = 0;
    bool checksum_ok = true, mem_ok = true;
    std::string details;

    for (const auto& p : profiles) {
        RunStats rs = run_profile<ref::Context>(p, ref::create, ref::query_lcp, ref::compare_substrings, ref::destroy);
        RunStats cs = run_profile<cand::Context>(p, cand::create, cand::query_lcp, cand::compare_substrings, cand::destroy);
        ref_b += rs.build_ms;
        ref_q += rs.query_ms;
        cand_b += cs.build_ms;
        cand_q += cs.query_ms;
        max_ref_peak = std::max(max_ref_peak, rs.peak_bytes);
        max_cand_peak = std::max(max_cand_peak, cs.peak_bytes);
        max_limit = std::max(max_limit, p.mem_limit);
        if (rs.hash != cs.hash) {
            checksum_ok = false;
            details = std::string("checksum mismatch in ") + p.name;
        }
        if (cs.leak_bytes != 0 || rs.leak_bytes != 0) {
            mem_ok = false;
            details = std::string("memory leak detected in ") + p.name +
                      " cand_leak=" + std::to_string(cs.leak_bytes);
        }
        if (cs.peak_bytes > p.mem_limit) {
            mem_ok = false;
            details = std::string("memory limit exceeded in ") + p.name +
                      " peak=" + std::to_string(cs.peak_bytes) +
                      " limit=" + std::to_string(p.mem_limit);
        }
        std::fprintf(stderr,
                     "[%s] n=%zu ref_peak=%lld cand_peak=%lld limit=%lld "
                     "ref=(b:%.2f q:%.2f) cand=(b:%.2f q:%.2f)\n",
                     p.name, p.s.size(), (long long)rs.peak_bytes,
                     (long long)cs.peak_bytes, (long long)p.mem_limit,
                     rs.build_ms, rs.query_ms, cs.build_ms, cs.query_ms);
    }

    double ref_ms = ref_b + ref_q;
    double cand_ms = cand_b + cand_q;
    bool ok = checksum_ok && mem_ok;
    std::printf(
        "{\"ok\":%s,\"checksum_ok\":%s,\"mem_ok\":%s,"
        "\"ref_ms\":%.4f,\"cand_ms\":%.4f,"
        "\"build_ref_ms\":%.4f,\"build_cand_ms\":%.4f,"
        "\"query_ref_ms\":%.4f,\"query_cand_ms\":%.4f,"
        "\"mem_peak_bytes\":%lld,\"mem_limit_bytes\":%lld,"
        "\"ref_peak_bytes\":%lld,\"details\":\"%s\"}\n",
        ok ? "true" : "false", checksum_ok ? "true" : "false",
        mem_ok ? "true" : "false", ref_ms, cand_ms, ref_b, cand_b, ref_q,
        cand_q, (long long)max_cand_peak, (long long)max_limit,
        (long long)max_ref_peak, details.c_str());
    return 0;
}
