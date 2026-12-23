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

struct Instance {
    size_t n = 0;
    std::vector<int32_t> x, y;
    std::vector<uint8_t> ex, ey;
    void add(int32_t a, uint8_t ea, int32_t b, uint8_t eb) {
        x.push_back(a); ex.push_back(ea);
        y.push_back(b); ey.push_back(eb);
    }
};

bool check_valid(const Instance& inst, bool ref_sat, bool cand_sat, const uint8_t* ans, const char* label) {
    if (cand_sat != ref_sat) {
        std::fprintf(stderr, "[FAIL] %s: sat mismatch (ref=%d cand=%d n=%zu m=%zu)\n",
                     label, ref_sat ? 1 : 0, cand_sat ? 1 : 0, inst.n, inst.x.size());
        return false;
    }
    if (!cand_sat) return true;
    for (size_t i = 0; i < inst.n; ++i) {
        if (ans[i] != 0 && ans[i] != 1) {
            std::fprintf(stderr, "[FAIL] %s: out_ans[%zu]=%u invalid\n", label, i, ans[i]);
            return false;
        }
    }
    for (size_t i = 0; i < inst.x.size(); ++i) {
        if (ans[inst.x[i]] != inst.ex[i] && ans[inst.y[i]] != inst.ey[i]) {
            std::fprintf(stderr, "[FAIL] %s: clause %zu violated\n", label, i);
            return false;
        }
    }
    return true;
}

bool brute_sat(const Instance& inst) {
    size_t limit = size_t{1} << inst.n;
    for (size_t mask = 0; mask < limit; ++mask) {
        bool all_ok = true;
        for (size_t i = 0; i < inst.x.size(); ++i) {
            uint8_t ax = static_cast<uint8_t>((mask >> inst.x[i]) & 1U);
            uint8_t ay = static_cast<uint8_t>((mask >> inst.y[i]) & 1U);
            if (ax != inst.ex[i] && ay != inst.ey[i]) {
                all_ok = false;
                break;
            }
        }
        if (all_ok) return true;
    }
    return false;
}

bool run_exact(const Instance& inst, const char* label, bool check_brute = false) {
    // Allocate exact-sized heap buffers (no padding) so ASan catches any 1-byte OOB.
    const size_t m = inst.x.size();
    int32_t* xp = m ? new int32_t[m] : nullptr;
    uint8_t* exp = m ? new uint8_t[m] : nullptr;
    int32_t* yp = m ? new int32_t[m] : nullptr;
    uint8_t* eyp = m ? new uint8_t[m] : nullptr;
    if (m) {
        std::memcpy(xp, inst.x.data(), m * sizeof(int32_t));
        std::memcpy(exp, inst.ex.data(), m * sizeof(uint8_t));
        std::memcpy(yp, inst.y.data(), m * sizeof(int32_t));
        std::memcpy(eyp, inst.ey.data(), m * sizeof(uint8_t));
    }
    uint8_t* r_ans = inst.n ? new uint8_t[inst.n] : nullptr;
    uint8_t* c_ans = inst.n ? new uint8_t[inst.n] : nullptr;
    if (inst.n) {
        std::memset(r_ans, 0xAA, inst.n);
        std::memset(c_ans, 0x55, inst.n);
    }
    bool r_sat = ref::solve_2sat(inst.n, m, xp, exp, yp, eyp, r_ans);
    bool c_sat = cand::solve_2sat(inst.n, m, xp, exp, yp, eyp, c_ans);
    bool ok = check_valid(inst, r_sat, r_sat, r_ans, "ref-self")
           && check_valid(inst, r_sat, c_sat, c_ans, label);
    if (ok && check_brute) {
        bool b_sat = brute_sat(inst);
        if (r_sat != b_sat || c_sat != b_sat) {
            std::fprintf(stderr, "[FAIL] %s: brute mismatch\n", label);
            ok = false;
        }
    }
    delete[] xp; delete[] exp; delete[] yp; delete[] eyp;
    delete[] r_ans; delete[] c_ans;
    return ok;
}

Instance make_planted(bench_rng::Xoshiro256ss& rng, size_t n, size_t m) {
    Instance inst;
    inst.n = n;
    std::vector<uint8_t> sol(n);
    for (size_t i = 0; i < n; ++i) sol[i] = static_cast<uint8_t>(rng.next_u64() & 1ULL);
    for (size_t i = 0; i < m; ++i) {
        int32_t a = static_cast<int32_t>(rng.bounded(n));
        int32_t b = static_cast<int32_t>(rng.bounded(n));
        uint8_t ea = static_cast<uint8_t>(rng.next_u64() & 1ULL);
        uint8_t eb = static_cast<uint8_t>(rng.next_u64() & 1ULL);
        if (sol[a] != ea && sol[b] != eb) {
            if (rng.next_u64() & 1ULL) ea = sol[a];
            else eb = sol[b];
        }
        inst.add(a, ea, b, eb);
    }
    return inst;
}

Instance make_raw(bench_rng::Xoshiro256ss& rng, size_t n, size_t m) {
    Instance inst;
    inst.n = n;
    for (size_t i = 0; i < m; ++i) {
        int32_t a = static_cast<int32_t>(rng.bounded(n));
        int32_t b = static_cast<int32_t>(rng.bounded(n));
        inst.add(a, static_cast<uint8_t>(rng.next_u64() & 1ULL),
                 b, static_cast<uint8_t>(rng.next_u64() & 1ULL));
    }
    return inst;
}

bool test_exhaustive_small() {
    // All subsets of the 4 possible unit clauses for n=1
    for (uint32_t mask = 0; mask < (1U << 4); ++mask) {
        Instance inst; inst.n = 1;
        for (int b = 0; b < 4; ++b) {
            if (mask & (1U << b)) inst.add(0, static_cast<uint8_t>(b & 1), 0, static_cast<uint8_t>((b >> 1) & 1));
        }
        if (!run_exact(inst, "exhaustive_n1", true)) return false;
    }
    // All subsets of the 10 distinct non-trivial clauses on n=2 (6 cross + 2 unit + 2 taut)
    const int c_x[]  = {0, 0, 0, 0, 0, 0, 1, 1, 0, 0};
    const int c_ex[] = {0, 0, 1, 1, 0, 1, 0, 1, 0, 1};
    const int c_y[]  = {1, 1, 1, 1, 0, 0, 1, 1, 0, 0};
    const int c_ey[] = {0, 1, 0, 1, 0, 1, 0, 1, 1, 0};
    for (uint32_t mask = 0; mask < (1U << 10); ++mask) {
        Instance inst; inst.n = 2;
        for (int b = 0; b < 10; ++b) {
            if (mask & (1U << b)) {
                inst.add(c_x[b], static_cast<uint8_t>(c_ex[b]), c_y[b], static_cast<uint8_t>(c_ey[b]));
            }
        }
        if (!run_exact(inst, "exhaustive_n2", true)) return false;
    }
    // Systematic small n=3..6 checked against brute force
    bench_rng::Xoshiro256ss rng(0x5EED03E2A70001ULL);
    for (int t = 0; t < 120; ++t) {
        size_t n = 3 + static_cast<size_t>(rng.bounded(4));
        size_t m = static_cast<size_t>(rng.bounded(n * 3 + 2));
        if (!run_exact(make_raw(rng, n, m), "small_brute", true)) return false;
    }
    return true;
}

bool test_antitests() {
    const size_t sizes[] = {0, 1, 2, 7, 8, 9, 15, 16, 17, 31, 32, 33, 63, 64, 65, 127, 128, 129};
    bench_rng::Xoshiro256ss rng(0xA171030000002ULL);
    for (size_t n : sizes) {
        // Empty formula
        if (!run_exact(Instance{n, {}, {}, {}, {}}, "size_empty")) return false;
        if (n == 0) continue;
        // Implication chain forcing alternating values (SAT)
        Instance chain; chain.n = n;
        for (size_t i = 0; i + 1 < n; ++i) {
            chain.add(static_cast<int32_t>(i), static_cast<uint8_t>(i & 1),
                      static_cast<int32_t>(i + 1), static_cast<uint8_t>((i + 1) & 1));
        }
        chain.add(0, 1, 0, 1);
        if (!run_exact(chain, "chain_sat")) return false;
        // Contradictory ring forcing x_0 == !x_0 (UNSAT when n >= 2)
        if (n >= 2) {
            Instance ring; ring.n = n;
            for (size_t i = 0; i + 1 < n; ++i) {
                ring.add(static_cast<int32_t>(i), 0, static_cast<int32_t>(i + 1), 1);
                ring.add(static_cast<int32_t>(i), 1, static_cast<int32_t>(i + 1), 0);
            }
            ring.add(static_cast<int32_t>(n - 1), 0, 0, 0);
            ring.add(static_cast<int32_t>(n - 1), 1, 0, 1);
            if (!run_exact(ring, "ring_unsat")) return false;
        }
        // Duplicate self-clauses and tautologies
        Instance dup; dup.n = n;
        for (size_t i = 0; i < n; ++i) {
            int32_t v = static_cast<int32_t>(i);
            dup.add(v, 0, v, 1);
            dup.add(v, 1, v, 1);
            dup.add(v, 1, v, 1);
        }
        if (!run_exact(dup, "dup_taut")) return false;
        // Planted dense at exact boundary sizes
        if (!run_exact(make_planted(rng, n, n * 4), "size_planted")) return false;
    }
    return true;
}

bool test_stress_and_reuse() {
    bench_rng::Xoshiro256ss rng(0x9C0FFEE03123456ULL);
    for (int t = 0; t < 75; ++t) {
        size_t n = static_cast<size_t>(rng.range_i64(2, 400));
        size_t m = 0;
        Instance inst;
        if (t % 3 == 0) {
            m = static_cast<size_t>(rng.range_i64(static_cast<int64_t>(n), static_cast<int64_t>(n * 6)));
            inst = make_planted(rng, n, m);
        } else if (t % 3 == 1) {
            // Near 2-SAT phase transition (m ~ n)
            m = static_cast<size_t>(rng.range_i64(static_cast<int64_t>(n / 2), static_cast<int64_t>(n * 2)));
            inst = make_raw(rng, n, m);
        } else {
            // Planted + 1 contradictory pair -> mostly UNSAT
            m = static_cast<size_t>(rng.range_i64(0, static_cast<int64_t>(n * 3)));
            inst = make_planted(rng, n, m);
            int32_t v = static_cast<int32_t>(rng.bounded(n));
            inst.add(v, 0, v, 0);
            inst.add(v, 1, v, 1);
        }
        if (!run_exact(inst, "stress")) return false;
    }
    // Deep chain (safe for recursive DFS under ASan)
    Instance deep; deep.n = 1500;
    for (size_t i = 0; i + 1 < deep.n; ++i) {
        deep.add(static_cast<int32_t>(i), 0, static_cast<int32_t>(i + 1), 1);
    }
    deep.add(0, 1, 0, 1);
    if (!run_exact(deep, "deep_chain")) return false;

    // Reuse A -> B -> A at the exact same output buffer address
    const size_t n = 64;
    Instance A = make_planted(rng, n, n * 3);
    Instance B = make_planted(rng, n, n * 3);
    B.add(7, 0, 7, 0); B.add(7, 1, 7, 1);  // force B UNSAT
    std::vector<uint8_t> r_buf(n, 0xCC), c_buf(n, 0xCC);
    const Instance* seq[3] = {&A, &B, &A};
    for (int k = 0; k < 3; ++k) {
        const Instance& I = *seq[k];
        bool r_sat = ref::solve_2sat(I.n, I.x.size(), I.x.data(), I.ex.data(), I.y.data(), I.ey.data(), r_buf.data());
        bool c_sat = cand::solve_2sat(I.n, I.x.size(), I.x.data(), I.ex.data(), I.y.data(), I.ey.data(), c_buf.data());
        if (!check_valid(I, r_sat, c_sat, c_buf.data(), "reuse_ABA")) return false;
    }
    return true;
}

}  // namespace

int main() {
    if (!test_exhaustive_small()) return 1;
    if (!test_antitests()) return 1;
    if (!test_stress_and_reuse()) return 1;
    std::printf("hidden verify PASS\n");
    return 0;
}
