#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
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
    size_t n = 0;
    std::vector<int32_t> x, y;
    std::vector<uint8_t> ex, ey;
    void add(int32_t a, uint8_t ea, int32_t b, uint8_t eb) {
        x.push_back(a); ex.push_back(ea);
        y.push_back(b); ey.push_back(eb);
    }
};

bool check_valid(const Instance& inst, bool ref_sat, bool cand_sat, const std::vector<uint8_t>& ans, const char* label) {
    if (cand_sat != ref_sat) {
        std::fprintf(stderr, "[FAIL] %s: sat mismatch (ref=%d cand=%d)\n", label, ref_sat ? 1 : 0, cand_sat ? 1 : 0);
        return false;
    }
    if (!cand_sat) return true;
    for (size_t i = 0; i < inst.n; ++i) {
        if (ans[i] != 0 && ans[i] != 1) {
            std::fprintf(stderr, "[FAIL] %s: out_ans[%zu]=%u not in {0,1}\n", label, i, ans[i]);
            return false;
        }
    }
    for (size_t i = 0; i < inst.x.size(); ++i) {
        bool ok = (ans[inst.x[i]] == inst.ex[i]) || (ans[inst.y[i]] == inst.ey[i]);
        if (!ok) {
            std::fprintf(stderr, "[FAIL] %s: clause %zu violated\n", label, i);
            return false;
        }
    }
    return true;
}

bool run_case(const Instance& inst, const char* label) {
    std::vector<uint8_t> r_ans(inst.n, 2), c_ans(inst.n, 2);
    const int32_t* xp = inst.x.empty() ? nullptr : inst.x.data();
    const uint8_t* exp = inst.ex.empty() ? nullptr : inst.ex.data();
    const int32_t* yp = inst.y.empty() ? nullptr : inst.y.data();
    const uint8_t* eyp = inst.ey.empty() ? nullptr : inst.ey.data();
    bool r_sat = ref::solve_2sat(inst.n, inst.x.size(), xp, exp, yp, eyp, inst.n ? r_ans.data() : nullptr);
    bool c_sat = cand::solve_2sat(inst.n, inst.x.size(), xp, exp, yp, eyp, inst.n ? c_ans.data() : nullptr);
    if (!check_valid(inst, r_sat, r_sat, r_ans, "ref-self")) return false;
    return check_valid(inst, r_sat, c_sat, c_ans, label);
}

Instance make_random_sat(Rng& rng, size_t n, size_t m) {
    Instance inst;
    inst.n = n;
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
        inst.add(a, ea, b, eb);
    }
    return inst;
}

Instance make_random_raw(Rng& rng, size_t n, size_t m) {
    Instance inst;
    inst.n = n;
    for (size_t i = 0; i < m; ++i) {
        int32_t a = rng.range_i32(0, static_cast<int32_t>(n - 1));
        int32_t b = rng.range_i32(0, static_cast<int32_t>(n - 1));
        inst.add(a, static_cast<uint8_t>(rng.next() & 1ULL), b, static_cast<uint8_t>(rng.next() & 1ULL));
    }
    return inst;
}

}  // namespace

int main() {
    if (!run_case(Instance{0, {}, {}, {}, {}}, "empty")) return 1;
    if (!run_case(Instance{1, {}, {}, {}, {}}, "single_no_clause")) return 1;
    {
        Instance u; u.n = 1; u.add(0, 1, 0, 1); u.add(0, 0, 0, 0);
        if (!run_case(u, "unsat_unit")) return 1;
    }
    {
        Instance s; s.n = 3;
        s.add(0, 1, 1, 1); s.add(1, 0, 2, 1); s.add(2, 0, 0, 0);
        if (!run_case(s, "small_cycle")) return 1;
    }
    Rng rng(0xD03C0FFEE1234567ULL);
    for (int t = 0; t < 25; ++t) {
        size_t n = static_cast<size_t>(rng.range_i32(1, 80));
        size_t m = static_cast<size_t>(rng.range_i32(0, static_cast<int32_t>(n * 3)));
        Instance inst = (t % 2 == 0) ? make_random_sat(rng, n, m) : make_random_raw(rng, n, m);
        if (!run_case(inst, "dev_random")) return 1;
    }
    std::printf("dev_verify PASS\n");
    return 0;
}
