#define CONST_EVAL_TRACK_MEM
#include "common/bench_util.hpp"
#include "common/rng.hpp"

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

struct Query {
    uint32_t op;
    int32_t u;
    int32_t v;
    int64_t val;
};

template <class CreateFn, class DestroyFn>
double bench_build(size_t n, const std::vector<int32_t>& u, const std::vector<int32_t>& v,
                   const std::vector<int64_t>& init, CreateFn cr, DestroyFn ds,
                   int64_t& peak_bytes, int64_t& leak_bytes) {
    std::vector<double> samples;
    samples.reserve(7);
    int64_t max_peak = 0;
    int64_t max_leak = 0;
    for (int r = 0; r < 7; ++r) {
        bench_util::MemScope ms;
        auto t0 = std::chrono::steady_clock::now();
        auto* ctx = cr(n, u.data(), v.data(), init.data());
        bench_util::do_not_optimize(ctx);
        ds(ctx);
        auto t1 = std::chrono::steady_clock::now();
        if (ms.peak() > max_peak) max_peak = ms.peak();
        if (ms.current() > max_leak) max_leak = ms.current();
        samples.push_back(bench_util::elapsed_ms(t0, t1));
    }
    peak_bytes = max_peak;
    leak_bytes = max_leak;
    return bench_util::median_ms(samples);
}

template <class CreateFn, class ApplyFn, class DestroyFn>
double bench_query(size_t n, const std::vector<int32_t>& u, const std::vector<int32_t>& v,
                   const std::vector<int64_t>& init, const std::vector<Query>& qs,
                   CreateFn cr, ApplyFn ap, DestroyFn ds,
                   int64_t& peak_bytes, int64_t& leak_bytes, uint64_t& checksum) {
    std::vector<double> samples;
    samples.reserve(7);
    int64_t max_peak = 0;
    int64_t max_leak = 0;
    uint64_t last_hash = 0;
    for (int r = 0; r < 7; ++r) {
        bench_util::MemScope ms;
        auto* ctx = cr(n, u.data(), v.data(), init.data());
        int64_t last_ans = 0;
        bench_util::Hash64 h;
        auto t0 = std::chrono::steady_clock::now();
        for (const auto& q : qs) {
            uint64_t mix = static_cast<uint64_t>(last_ans);
            int32_t a = static_cast<int32_t>((static_cast<uint64_t>(q.u) + mix) % n);
            int32_t b = static_cast<int32_t>((static_cast<uint64_t>(q.v) + (mix >> 3)) % n);
            int64_t val = q.val;
            int64_t ans = ap(ctx, q.op, a, b, val);
            if (q.op >= 2) last_ans = ans;
            h.add_i64(ans);
        }
        bench_util::do_not_optimize(last_ans);
        auto t1 = std::chrono::steady_clock::now();
        ds(ctx);
        if (ms.peak() > max_peak) max_peak = ms.peak();
        if (ms.current() > max_leak) max_leak = ms.current();
        last_hash = h.value();
        samples.push_back(bench_util::elapsed_ms(t0, t1));
    }
    peak_bytes = max_peak;
    leak_bytes = max_leak;
    checksum = last_hash;
    return bench_util::median_ms(samples);
}

}  // namespace

int main() {
    constexpr size_t N = 100000;
    constexpr size_t Q = 180000;
    bench_rng::Xoshiro256ss rng(0x9b7e5c3a1d2f4b68ULL);

    std::vector<int32_t> u(N - 1), v(N - 1);
    std::vector<int64_t> init(N);
    for (size_t i = 0; i < N; ++i) {
        init[i] = rng.range_i64(-1000000, 1000000);
    }
    // Random tree mixed with some local parent chains (depth stays small for recursive HLD).
    for (size_t i = 1; i < N; ++i) {
        size_t p = (i % 5 == 0) ? rng.bounded(i) : (rng.bounded(10) < 3 ? i - 1 : rng.bounded(i));
        u[i - 1] = static_cast<int32_t>(i);
        v[i - 1] = static_cast<int32_t>(p);
    }

    std::vector<Query> qs(Q);
    for (size_t i = 0; i < Q; ++i) {
        uint32_t op = static_cast<uint32_t>(rng.bounded(4));
        qs[i] = {op,
                 static_cast<int32_t>(rng.bounded(N)),
                 static_cast<int32_t>(rng.bounded(N)),
                 rng.range_i64(-100000, 100000)};
    }

    // Warmup
    {
        auto* rctx = ref::create(N, u.data(), v.data(), init.data());
        auto* cctx = cand::create(N, u.data(), v.data(), init.data());
        int64_t s = 0;
        for (size_t i = 0; i < 2000; ++i) {
            s += ref::apply_op(rctx, qs[i].op, qs[i].u, qs[i].v, qs[i].val);
            s += cand::apply_op(cctx, qs[i].op, qs[i].u, qs[i].v, qs[i].val);
        }
        bench_util::do_not_optimize(s);
        ref::destroy(rctx);
        cand::destroy(cctx);
    }

    int64_t rb_peak = 0, rb_leak = 0, cb_peak = 0, cb_leak = 0;
    double build_ref_ms = bench_build(N, u, v, init, ref::create, ref::destroy, rb_peak, rb_leak);
    double build_cand_ms = bench_build(N, u, v, init, cand::create, cand::destroy, cb_peak, cb_leak);

    int64_t rq_peak = 0, rq_leak = 0, cq_peak = 0, cq_leak = 0;
    uint64_t r_chk = 0, c_chk = 0;
    double query_ref_ms = bench_query(N, u, v, init, qs, ref::create, ref::apply_op, ref::destroy, rq_peak, rq_leak, r_chk);
    double query_cand_ms = bench_query(N, u, v, init, qs, cand::create, cand::apply_op, cand::destroy, cq_peak, cq_leak, c_chk);

    int64_t ref_peak = rq_peak > rb_peak ? rq_peak : rb_peak;
    int64_t cand_peak = cq_peak > cb_peak ? cq_peak : cb_peak;
    int64_t mem_limit = static_cast<int64_t>(256 * N + 65536);

    bool checksum_ok = (r_chk == c_chk);
    bool mem_ok = (cand_peak <= mem_limit) && (cb_leak == 0) && (cq_leak == 0);
    bool ok = checksum_ok && mem_ok;

    std::printf(
        "{\"ok\":%s,\"checksum_ok\":%s,\"mem_ok\":%s,"
        "\"ref_ms\":%.4f,\"cand_ms\":%.4f,"
        "\"build_ref_ms\":%.4f,\"build_cand_ms\":%.4f,"
        "\"query_ref_ms\":%.4f,\"query_cand_ms\":%.4f,"
        "\"mem_peak_bytes\":%lld,\"ref_peak_bytes\":%lld,\"mem_limit_bytes\":%lld,"
        "\"details\":\"%s\"}\n",
        ok ? "true" : "false",
        checksum_ok ? "true" : "false",
        mem_ok ? "true" : "false",
        query_ref_ms + build_ref_ms, query_cand_ms + build_cand_ms,
        build_ref_ms, build_cand_ms,
        query_ref_ms, query_cand_ms,
        static_cast<long long>(cand_peak),
        static_cast<long long>(ref_peak),
        static_cast<long long>(mem_limit),
        !checksum_ok ? "checksum mismatch" : (!mem_ok ? "memory limit exceeded or leaked" : ""));
    return 0;
}
