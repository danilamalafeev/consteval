#define CONST_EVAL_TRACK_MEM
#include "common/bench_util.hpp"
#include "common/rng.hpp"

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

struct RawOp {
    uint32_t op;
    uint32_t a, b;
    uint64_t x;
};

struct Profile {
    const char* name;
    size_t n;
    std::vector<int64_t> init;
    std::vector<RawOp> ops;
    uint64_t findx_mod;
};

Profile make_profile(const char* name, uint64_t seed, size_t n, size_t q,
                     int w_ass, int w_add, int w_sum, int w_find) {
    bench_rng::Xoshiro256ss rng(seed);
    Profile p{name, n, std::vector<int64_t>(n), std::vector<RawOp>(q), static_cast<uint64_t>(n) * 600ULL + 1ULL};
    for (size_t i = 0; i < n; ++i) p.init[i] = static_cast<int64_t>(rng.bounded(1000ULL));
    int w_tot = w_ass + w_add + w_sum + w_find;
    for (size_t i = 0; i < q; ++i) {
        int pick = static_cast<int>(rng.bounded(static_cast<uint64_t>(w_tot)));
        uint32_t op = 0;
        if (pick < w_ass) op = 0;
        else if (pick < w_ass + w_add) op = 1;
        else if (pick < w_ass + w_add + w_sum) op = 2;
        else op = 3;
        p.ops[i] = RawOp{op, static_cast<uint32_t>(rng.next_u64()),
                         static_cast<uint32_t>(rng.next_u64()), rng.next_u64()};
    }
    return p;
}

template <typename CreateFn, typename ApplyFn, typename DestroyFn>
void bench_profile(CreateFn create_fn, ApplyFn apply_fn, DestroyFn destroy_fn,
                   const Profile& p, double& build_ms, double& query_ms, uint64_t& out_hash) {
    const uint64_t un = static_cast<uint64_t>(p.n);
    std::vector<double> b_samples, q_samples;
    b_samples.reserve(7);
    q_samples.reserve(7);

    // Warmup
    {
        auto* ctx = create_fn(p.init.data(), p.n);
        bench_util::do_not_optimize(ctx);
        destroy_fn(ctx);
    }

    for (int it = 0; it < 7; ++it) {
        auto t0 = std::chrono::steady_clock::now();
        auto* ctx = create_fn(p.init.data(), p.n);
        bench_util::do_not_optimize(ctx);
        destroy_fn(ctx);
        auto t1 = std::chrono::steady_clock::now();
        bench_util::clobber_memory();
        b_samples.push_back(bench_util::elapsed_ms(t0, t1));
    }

    uint64_t final_h = 0;
    for (int it = 0; it < 7; ++it) {
        auto* ctx = create_fn(p.init.data(), p.n);
        int64_t last_ans = 0;
        bench_util::Hash64 h;
        auto t0 = std::chrono::steady_clock::now();
        for (const auto& q : p.ops) {
            uint64_t mix = static_cast<uint64_t>(last_ans);
            int32_t l = static_cast<int32_t>((q.a ^ mix) % un);
            int32_t r = static_cast<int32_t>((q.b ^ (mix >> 1)) % un);
            if (l > r) { int32_t t = l; l = r; r = t; }
            int64_t x = 0;
            if (q.op == 0) x = static_cast<int64_t>((q.x + mix) % 1001ULL);
            else if (q.op == 1) x = static_cast<int64_t>((q.x + mix) % 201ULL);
            else if (q.op == 3) x = static_cast<int64_t>((q.x ^ mix) % p.findx_mod);
            int64_t res = apply_fn(ctx, q.op, l, r, x);
            last_ans = res;
            h.add_i64(res);
        }
        auto t1 = std::chrono::steady_clock::now();
        final_h = h.value();
        bench_util::do_not_optimize(final_h);
        destroy_fn(ctx);
        q_samples.push_back(bench_util::elapsed_ms(t0, t1));
    }
    build_ms = bench_util::median_ms(std::move(b_samples));
    query_ms = bench_util::median_ms(std::move(q_samples));
    out_hash = final_h;
}

}  // namespace

int main() {
    std::vector<Profile> profiles;
    profiles.push_back(make_profile("mixed_all", 0x04A1B2C3D4E50001ULL, 200000, 120000, 25, 25, 25, 25));
    profiles.push_back(make_profile("range_updates", 0x04A1B2C3D4E50002ULL, 200000, 120000, 40, 40, 20, 0));
    profiles.push_back(make_profile("findx_heavy", 0x04A1B2C3D4E50003ULL, 200000, 120000, 10, 15, 25, 50));

    int64_t max_peak = 0;
    int64_t mem_limit = static_cast<int64_t>(128ULL * 200000ULL + 65536ULL);
    bool mem_ok = true;
    for (const auto& p : profiles) {
        int64_t peak = 0;
        int64_t after = 0;
        {
            bench_util::MemScope ms;
            auto* ctx = cand::create(p.init.data(), p.n);
            bench_util::do_not_optimize(ctx);
            int64_t last_ans = 0;
            uint64_t un = static_cast<uint64_t>(p.n);
            for (const auto& q : p.ops) {
                uint64_t mix = static_cast<uint64_t>(last_ans);
                int32_t l = static_cast<int32_t>((q.a ^ mix) % un);
                int32_t r = static_cast<int32_t>((q.b ^ (mix >> 1)) % un);
                if (l > r) { int32_t t = l; l = r; r = t; }
                int64_t x = 0;
                if (q.op == 0) x = static_cast<int64_t>((q.x + mix) % 1001ULL);
                else if (q.op == 1) x = static_cast<int64_t>((q.x + mix) % 201ULL);
                else if (q.op == 3) x = static_cast<int64_t>((q.x ^ mix) % p.findx_mod);
                last_ans = cand::apply_op(ctx, q.op, l, r, x);
            }
            bench_util::do_not_optimize(last_ans);
            peak = ms.peak();
            cand::destroy(ctx);
            after = ms.current();
        }
        if (peak > max_peak) max_peak = peak;
        int64_t p_limit = static_cast<int64_t>(128ULL * p.n + 65536ULL);
        if (peak > p_limit || after != 0) mem_ok = false;
    }

    double b_ref = 0.0, b_cand = 0.0, q_ref = 0.0, q_cand = 0.0;
    bool checksum_ok = true;
    std::printf("{\"profiles\":[");
    for (size_t i = 0; i < profiles.size(); ++i) {
        const auto& p = profiles[i];
        double rbm = 0, rqm = 0, cbm = 0, cqm = 0;
        uint64_t rh = 0, ch = 0;
        if (i % 2 == 0) {
            bench_profile(ref::create, ref::apply_op, ref::destroy, p, rbm, rqm, rh);
            bench_profile(cand::create, cand::apply_op, cand::destroy, p, cbm, cqm, ch);
        } else {
            bench_profile(cand::create, cand::apply_op, cand::destroy, p, cbm, cqm, ch);
            bench_profile(ref::create, ref::apply_op, ref::destroy, p, rbm, rqm, rh);
        }
        bool ok = (rh == ch);
        if (!ok) checksum_ok = false;
        b_ref += rbm; b_cand += cbm;
        q_ref += rqm; q_cand += cqm;
        if (i) std::printf(",");
        std::printf("{\"name\":\"%s\",\"ref_ms\":%.4f,\"cand_ms\":%.4f,\"build_ref_ms\":%.4f,\"build_cand_ms\":%.4f,\"query_ref_ms\":%.4f,\"query_cand_ms\":%.4f,\"ok\":%s}",
                    p.name, rbm + rqm, cbm + cqm, rbm, cbm, rqm, cqm, ok ? "true" : "false");
    }
    double ref_ms = b_ref + q_ref;
    double cand_ms = b_cand + q_cand;
    bool all_ok = checksum_ok && mem_ok;
    std::printf("],\"ok\":%s,\"checksum_ok\":%s,\"mem_ok\":%s,\"mem_peak_bytes\":%lld,\"mem_limit_bytes\":%lld,\"ref_ms\":%.4f,\"cand_ms\":%.4f,\"build_ref_ms\":%.4f,\"build_cand_ms\":%.4f,\"query_ref_ms\":%.4f,\"query_cand_ms\":%.4f}\n",
                all_ok ? "true" : "false", checksum_ok ? "true" : "false", mem_ok ? "true" : "false",
                (long long)max_peak, (long long)mem_limit, ref_ms, cand_ms, b_ref, b_cand, q_ref, q_cand);
    return all_ok ? 0 : 1;
}
