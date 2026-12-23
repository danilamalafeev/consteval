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

struct PatSet {
    std::vector<char> blob;
    std::vector<uint32_t> off, len;
    size_t sum_len = 0;
    void add(const std::string& p) {
        off.push_back(static_cast<uint32_t>(blob.size()));
        len.push_back(static_cast<uint32_t>(p.size()));
        blob.insert(blob.end(), p.begin(), p.end());
        sum_len += p.size();
    }
};

struct Profile {
    const char* name;
    PatSet ps;
    std::vector<std::string> texts;
    int64_t mem_limit = 0;
};

std::string rand_str(bench_rng::Xoshiro256ss& rng, size_t n, int alpha) {
    std::string s(n, 'a');
    for (size_t i = 0; i < n; ++i)
        s[i] = static_cast<char>('a' + rng.bounded(alpha));
    return s;
}

Profile make_profile(const char* name, uint64_t seed, int num_pats, int min_l,
                     int max_l, int pat_alpha, int num_texts, size_t text_len,
                     int text_alpha, int dup_pct) {
    bench_rng::Xoshiro256ss rng(seed);
    Profile prof;
    prof.name = name;
    std::vector<std::string> pool;
    for (int i = 0; i < num_pats; ++i) {
        if (!pool.empty() && static_cast<int>(rng.bounded(100)) < dup_pct) {
            prof.ps.add(pool[rng.bounded(pool.size())]);
        } else {
            size_t L = min_l + rng.bounded(max_l - min_l + 1);
            std::string s = rand_str(rng, L, pat_alpha);
            pool.push_back(s);
            prof.ps.add(s);
        }
    }
    for (int i = 0; i < num_texts; ++i) {
        std::string t = rand_str(rng, text_len, text_alpha);
        // Inject occasional planted patterns to test hit paths.
        if (!pool.empty() && text_len > 64) {
            int injects = 200;
            for (int k = 0; k < injects; ++k) {
                const std::string& p = pool[rng.bounded(pool.size())];
                if (p.size() < text_len) {
                    size_t pos = rng.bounded(text_len - p.size());
                    std::copy(p.begin(), p.end(), t.begin() + pos);
                }
            }
        }
        prof.texts.push_back(std::move(t));
    }
    prof.mem_limit = static_cast<int64_t>(256ULL * prof.ps.sum_len + 65536ULL);
    return prof;
}

struct RunStats {
    double build_ms = 0.0;
    double query_ms = 0.0;
    int64_t peak_bytes = 0;
    int64_t leak_bytes = 0;
    uint64_t hash = 0;
};

template <class Ctx, class CreateFn, class CountFn, class DestroyFn>
RunStats run_profile(const Profile& p, CreateFn create_fn, CountFn count_fn,
                     DestroyFn destroy_fn) {
    RunStats st;
    const char* blob = p.ps.blob.data();
    const uint32_t* off = p.ps.off.data();
    const uint32_t* len = p.ps.len.data();
    size_t np = p.ps.len.size();

    // Warmup
    {
        Ctx* w = create_fn(blob, off, len, np);
        int64_t s = count_fn(w, p.texts[0].data(), std::min<size_t>(p.texts[0].size(), 65536));
        bench_util::do_not_optimize(s);
        destroy_fn(w);
    }

    // Build phase (create + destroy) with memory tracking.
    std::vector<double> b_ms;
    int64_t peak = 0;
    int64_t leak = 0;
    for (int it = 0; it < 5; ++it) {
        bench_util::mem_start();
        auto t0 = std::chrono::steady_clock::now();
        Ctx* ctx = create_fn(blob, off, len, np);
        bench_util::do_not_optimize(ctx);
        destroy_fn(ctx);
        auto t1 = std::chrono::steady_clock::now();
        bench_util::mem_stop();
        peak = std::max(peak, bench_util::g_mem_peak);
        if (bench_util::g_mem_current != 0) leak = bench_util::g_mem_current;
        b_ms.push_back(bench_util::elapsed_ms(t0, t1));
    }

    // Query phase (median of 7 runs) with memory tracking.
    std::vector<double> q_ms;
    q_ms.reserve(7);
    bench_util::mem_start();
    Ctx* ctx = create_fn(blob, off, len, np);
    peak = std::max(peak, bench_util::g_mem_peak);
    bench_util::Hash64 h;
    for (int it = 0; it < 7; ++it) {
        bench_util::Hash64 ih;
        auto t0 = std::chrono::steady_clock::now();
        for (const auto& t : p.texts) {
            int64_t cnt = count_fn(ctx, t.data(), t.size());
            ih.add_i64(cnt);
        }
        auto t1 = std::chrono::steady_clock::now();
        bench_util::do_not_optimize(ih.value());
        q_ms.push_back(bench_util::elapsed_ms(t0, t1));
        if (it == 0) h = ih;
    }
    destroy_fn(ctx);
    bench_util::mem_stop();
    peak = std::max(peak, bench_util::g_mem_peak);
    if (bench_util::g_mem_current != 0) leak = bench_util::g_mem_current;

    st.build_ms = bench_util::median_ms(std::move(b_ms));
    st.query_ms = bench_util::median_ms(std::move(q_ms));
    st.peak_bytes = peak;
    st.leak_bytes = leak;
    st.hash = h.value();
    return st;
}

}  // namespace

int main() {
    std::vector<Profile> profiles;
    profiles.push_back(make_profile("binary_dense", 0xA901ULL, 5000, 6, 18, 2, 3, 1500000, 2, 10));
    profiles.push_back(make_profile("small_alpha", 0xA902ULL, 12000, 5, 14, 6, 3, 1800000, 6, 5));
    profiles.push_back(make_profile("full_alpha", 0xA903ULL, 16000, 6, 16, 26, 3, 1800000, 26, 5));

    double ref_b = 0, ref_q = 0, cand_b = 0, cand_q = 0;
    int64_t max_cand_peak = 0, max_ref_peak = 0, max_limit = 0;
    bool checksum_ok = true, mem_ok = true;
    std::string details;

    for (const auto& p : profiles) {
        RunStats rs = run_profile<ref::Context>(p, ref::create, ref::count_matches, ref::destroy);
        RunStats cs = run_profile<cand::Context>(p, cand::create, cand::count_matches, cand::destroy);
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
                     "[%s] sum_len=%zu ref_peak=%lld cand_peak=%lld limit=%lld "
                     "ref=(b:%.2f q:%.2f) cand=(b:%.2f q:%.2f)\n",
                     p.name, p.ps.sum_len, (long long)rs.peak_bytes,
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
