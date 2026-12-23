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
    int64_t range_i64(int64_t lo, int64_t hi) {
        return lo + static_cast<int64_t>(next() % static_cast<uint64_t>(hi - lo + 1));
    }
};

bool run_seq(const std::vector<int64_t>& init, size_t ops, uint64_t seed, bool nonneg_only, const char* label) {
    Rng rng(seed);
    const size_t n = init.size();
    ref::Context* rc = ref::create(n ? init.data() : nullptr, n);
    cand::Context* cc = cand::create(n ? init.data() : nullptr, n);
    std::vector<int64_t> model = init;

    for (size_t i = 0; i < ops; ++i) {
        uint32_t op = n == 0 ? static_cast<uint32_t>(rng.range_i64(2, 3))
                             : static_cast<uint32_t>(rng.range_i64(0, 3));
        int32_t l = 0, r = 0;
        int64_t x = 0;
        if (n > 0 && op != 3) {
            l = static_cast<int32_t>(rng.range_i64(0, static_cast<int64_t>(n - 1)));
            r = static_cast<int32_t>(rng.range_i64(0, static_cast<int64_t>(n - 1)));
            if (l > r) { int32_t t = l; l = r; r = t; }
        }
        if (op == 0) {
            x = nonneg_only ? rng.range_i64(0, 50) : rng.range_i64(-50, 50);
            for (int32_t j = l; j <= r; ++j) model[j] = x;
        } else if (op == 1) {
            if (nonneg_only) {
                int64_t mn = model[l];
                for (int32_t j = l + 1; j <= r; ++j) if (model[j] < mn) mn = model[j];
                x = rng.range_i64(-mn, 50);
            } else {
                x = rng.range_i64(-50, 50);
            }
            for (int32_t j = l; j <= r; ++j) model[j] += x;
        } else if (op == 3) {
            if (!nonneg_only) continue;
            int64_t tot = 0;
            for (int64_t v : model) tot += v;
            x = rng.range_i64(-2, tot + 5);
        }
        int64_t rv = ref::apply_op(rc, op, l, r, x);
        int64_t cv = cand::apply_op(cc, op, l, r, x);
        if (rv != cv) {
            std::fprintf(stderr, "[FAIL] %s op=%u l=%d r=%d x=%lld ref=%lld cand=%lld\n",
                         label, op, l, r, (long long)x, (long long)rv, (long long)cv);
            ref::destroy(rc);
            cand::destroy(cc);
            return false;
        }
        if (op == 2 && n > 0) {
            int64_t expected = 0;
            for (int32_t j = l; j <= r; ++j) expected += model[j];
            if (cv != expected) {
                std::fprintf(stderr, "[FAIL] %s sum model mismatch\n", label);
                ref::destroy(rc);
                cand::destroy(cc);
                return false;
            }
        }
    }
    ref::destroy(rc);
    cand::destroy(cc);
    return true;
}

}  // namespace

int main() {
    if (!run_seq({}, 20, 0x1111ULL, true, "empty")) return 1;
    if (!run_seq({7}, 100, 0x2222ULL, true, "single_nonneg")) return 1;
    if (!run_seq({0, 1, 2, 3, 4, 5, 6}, 300, 0x3333ULL, true, "small_nonneg")) return 1;
    Rng rng(0x444455556666ULL);
    for (int t = 0; t < 15; ++t) {
        size_t n = static_cast<size_t>(rng.range_i64(1, 100));
        std::vector<int64_t> a(n);
        bool nn = (t % 3 != 0);
        for (size_t i = 0; i < n; ++i) a[i] = nn ? rng.range_i64(0, 20) : rng.range_i64(-20, 20);
        if (!run_seq(a, 250, 0x10000ULL + t, nn, "dev_rand")) return 1;
    }
    std::printf("dev_verify PASS\n");
    return 0;
}
