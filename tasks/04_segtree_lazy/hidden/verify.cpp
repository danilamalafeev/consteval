#include "common/rng.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#define TASK_NS ref
#include "interface.hpp"
#undef TASK_NS

#define TASK_NS cand
#include "interface.hpp"
#undef TASK_NS

namespace {

struct Op {
    uint32_t op;
    int32_t l, r;
    int64_t x;
};

int64_t brute_apply(std::vector<int64_t>& a, const Op& q) {
    const int32_t n = static_cast<int32_t>(a.size());
    if (n == 0) return 0;
    if (q.op == 0) {
        for (int32_t i = q.l; i <= q.r; ++i) a[i] = q.x;
        return 0;
    }
    if (q.op == 1) {
        for (int32_t i = q.l; i <= q.r; ++i) a[i] += q.x;
        return 0;
    }
    if (q.op == 2) {
        int64_t s = 0;
        for (int32_t i = q.l; i <= q.r; ++i) s += a[i];
        return s;
    }
    if (q.op == 3) {
        int64_t pref = 0;
        for (int32_t i = 0; i < n; ++i) {
            pref += a[i];
            if (pref > q.x) return i;
        }
        return n;
    }
    return 0;
}

bool check_trace(const std::vector<int64_t>& init, const std::vector<Op>& ops, const char* label, bool use_model = true) {
    const size_t n = init.size();
    int64_t* raw = n ? new int64_t[n] : nullptr;
    if (n) std::memcpy(raw, init.data(), n * sizeof(int64_t));
    ref::Context* rc = ref::create(raw, n);
    cand::Context* cc = cand::create(raw, n);
    std::vector<int64_t> model = init;
    bool ok = true;
    for (size_t i = 0; i < ops.size(); ++i) {
        const auto& q = ops[i];
        int64_t rv = ref::apply_op(rc, q.op, q.l, q.r, q.x);
        int64_t cv = cand::apply_op(cc, q.op, q.l, q.r, q.x);
        int64_t mv = use_model ? brute_apply(model, q) : rv;
        if (rv != cv || rv != mv) {
            std::fprintf(stderr, "[FAIL] %s step=%zu n=%zu op=%u [%d,%d] x=%lld ref=%lld cand=%lld model=%lld\n",
                         label, i, n, q.op, q.l, q.r, (long long)q.x, (long long)rv, (long long)cv, (long long)mv);
            ok = false;
            break;
        }
    }
    ref::destroy(rc);
    cand::destroy(cc);
    delete[] raw;
    return ok;
}

std::vector<Op> gen_ops(bench_rng::Xoshiro256ss& rng, std::vector<int64_t> a, size_t cnt, bool nonneg, int64_t mag) {
    const int32_t n = static_cast<int32_t>(a.size());
    std::vector<Op> ops;
    ops.reserve(cnt);
    for (size_t i = 0; i < cnt; ++i) {
        uint32_t op = n == 0 ? static_cast<uint32_t>(rng.range_i64(2, 3))
                             : static_cast<uint32_t>(rng.range_i64(0, nonneg ? 3 : 2));
        int32_t l = 0, r = 0;
        int64_t x = 0;
        if (n > 0 && op != 3) {
            if (rng.bounded(12) == 0) { l = 0; r = n - 1; }
            else if (rng.bounded(8) == 0) { l = r = static_cast<int32_t>(rng.bounded(static_cast<uint64_t>(n))); }
            else {
                l = static_cast<int32_t>(rng.bounded(static_cast<uint64_t>(n)));
                r = static_cast<int32_t>(rng.bounded(static_cast<uint64_t>(n)));
                if (l > r) { int32_t t = l; l = r; r = t; }
            }
        }
        if (op == 0) {
            x = nonneg ? rng.range_i64(0, mag) : rng.range_i64(-mag, mag);
            for (int32_t j = l; j <= r; ++j) a[j] = x;
        } else if (op == 1) {
            if (nonneg && n > 0) {
                int64_t mn = a[l];
                for (int32_t j = l + 1; j <= r; ++j) if (a[j] < mn) mn = a[j];
                int64_t lo = -mn;
                x = rng.range_i64(lo > -mag ? lo : -mag, mag);
            } else {
                x = rng.range_i64(-mag, mag);
            }
            for (int32_t j = l; j <= r; ++j) a[j] += x;
        } else if (op == 3 && n > 0) {
            int64_t tot = 0;
            for (int64_t v : a) tot += v;
            int pick = static_cast<int>(rng.bounded(5));
            if (pick == 0) x = -1;
            else if (pick == 1) x = 0;
            else if (pick == 2) x = tot > 0 ? tot - 1 : 0;
            else if (pick == 3) x = tot;
            else x = rng.range_i64(0, tot + 3);
        }
        ops.push_back(Op{op, l, r, x});
    }
    return ops;
}

bool test_exhaustive_and_anti() {
    // Exhaustive all-pairs patterns on n=1..4
    bench_rng::Xoshiro256ss rng(0x04E5E67A110001ULL);
    for (size_t n = 1; n <= 4; ++n) {
        std::vector<int64_t> init(n, 0);
        for (size_t i = 0; i < n; ++i) init[i] = static_cast<int64_t>(i);
        std::vector<Op> ops;
        for (int32_t l = 0; l < static_cast<int32_t>(n); ++l) {
            for (int32_t r = l; r < static_cast<int32_t>(n); ++r) {
                ops.push_back(Op{0, l, r, 3});
                ops.push_back(Op{1, l, r, 2});
                ops.push_back(Op{2, l, r, 0});
                ops.push_back(Op{3, 0, 0, -1});
                ops.push_back(Op{3, 0, 0, 0});
                ops.push_back(Op{3, 0, 0, static_cast<int64_t>(n * 5)});
                ops.push_back(Op{0, l, r, 0});
                ops.push_back(Op{2, 0, static_cast<int32_t>(n - 1), 0});
            }
        }
        if (!check_trace(init, ops, "exhaustive_small")) return false;
    }
    // Boundary sizes anti-tests
    const size_t sizes[] = {0, 1, 2, 7, 8, 9, 15, 16, 17, 31, 32, 33, 63, 64, 65, 127, 128, 129};
    for (size_t n : sizes) {
        std::vector<int64_t> zeros(n, 0);
        if (!check_trace(zeros, gen_ops(rng, zeros, 180, true, 100), "size_zeros_nn")) return false;
        if (n > 0) {
            std::vector<int64_t> big(n, 1000000000000LL);
            std::vector<Op> eops = {
                {2, 0, static_cast<int32_t>(n - 1), 0},
                {3, 0, 0, 0},
                {3, 0, 0, static_cast<int64_t>(n) * 1000000000000LL - 1},
                {3, 0, 0, static_cast<int64_t>(n) * 1000000000000LL},
                {1, 0, static_cast<int32_t>(n - 1), -1000000000000LL},
                {2, 0, static_cast<int32_t>(n - 1), 0},
                {0, 0, static_cast<int32_t>(n - 1), -500000000000LL},
                {2, 0, static_cast<int32_t>(n - 1), 0},
                {1, 0, static_cast<int32_t>(n - 1), 500000000000LL},
                {0, 0, 0, 1},
                {3, 0, 0, 0},
                {3, 0, 0, 1},
                {2, static_cast<int32_t>(n - 1), 0, 0},
            };
            if (!check_trace(big, eops, "size_extreme")) return false;
        }
    }
    return true;
}

bool test_stress_and_reuse() {
    bench_rng::Xoshiro256ss rng(0x04579E55A11BEEFULL);
    for (int t = 0; t < 70; ++t) {
        size_t n = static_cast<size_t>(rng.range_i64(1, 300));
        bool nonneg = (t % 3 != 0);
        int64_t mag = (t % 5 == 0) ? 1000000LL : 50LL;
        std::vector<int64_t> a(n);
        for (size_t i = 0; i < n; ++i) a[i] = nonneg ? rng.range_i64(0, mag) : rng.range_i64(-mag, mag);
        if (!check_trace(a, gen_ops(rng, a, 250, nonneg, mag), "stress")) return false;
    }
    // Reuse A -> B -> A with simultaneous contexts
    std::vector<int64_t> a1(65, 3), a2(129, 7);
    auto* r1 = ref::create(a1.data(), a1.size());
    auto* c1 = cand::create(a1.data(), a1.size());
    auto* r2 = ref::create(a2.data(), a2.size());
    auto* c2 = cand::create(a2.data(), a2.size());
    bool ok = (ref::apply_op(r1, 2, 0, 64, 0) == cand::apply_op(c1, 2, 0, 64, 0))
           && (ref::apply_op(r2, 2, 0, 128, 0) == cand::apply_op(c2, 2, 0, 128, 0));
    ref::destroy(r2); cand::destroy(c2);
    ok = ok && (ref::apply_op(r1, 0, 10, 50, 9) == cand::apply_op(c1, 0, 10, 50, 9));
    ok = ok && (ref::apply_op(r1, 1, 20, 64, 4) == cand::apply_op(c1, 1, 20, 64, 4));
    ok = ok && (ref::apply_op(r1, 2, 0, 64, 0) == cand::apply_op(c1, 2, 0, 64, 0));
    ok = ok && (ref::apply_op(r1, 3, 0, 0, 100) == cand::apply_op(c1, 3, 0, 0, 100));
    ref::destroy(r1); cand::destroy(c1);
    return ok;
}

}  // namespace

int main() {
    if (!test_exhaustive_and_anti()) return 1;
    if (!test_stress_and_reuse()) return 1;
    std::printf("hidden verify PASS\n");
    return 0;
}
