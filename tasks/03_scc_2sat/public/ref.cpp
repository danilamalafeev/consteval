#include "interface.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace TASK_NS {
namespace {

using std::min;
using std::vector;

// Tarjan SCC + 2-SAT O(V + E), 0-idx.
// comp[u] in reverse top-order; ans[i] in {0, 1}.
struct TwoSAT {
    int n, comps = 0, timer = 0;
    vector<vector<int>> al;
    vector<int> id, low, st, isst, comp, ans;

    TwoSAT(int n = 0)
        : n(n), al(2 * n), id(2 * n, -1), low(2 * n, -1),
          isst(2 * n, 0), comp(2 * n, -1), ans(n) {}

    // Var i, val (0/1): node = (i << 1) ^ val
    // Clause (x == ex) OR (y == ey): (!ex->ey) & (!ey->ex)
    void add_or(int x, int ex, int y, int ey) {
        al[(x << 1) ^ ex ^ 1].push_back((y << 1) ^ ey);
        al[(y << 1) ^ ey ^ 1].push_back((x << 1) ^ ex);
    }

    void dfs(int v) {
        id[v] = low[v] = timer++;
        st.push_back(v);
        isst[v] = 1;
        for (auto u : al[v]) {
            if (isst[u]) low[v] = min(low[v], id[u]);
            else if (id[u] == -1) {
                dfs(u);
                low[v] = min(low[v], low[u]);
            }
        }
        if (low[v] != id[v]) return;
        while (!st.empty()) {
            int u = st.back();
            comp[u] = comps;
            isst[u] = 0;
            st.pop_back();
            if (u == v) break;
        }
        ++comps;
    }

    bool solve() {
        for (int i = 0; i < 2 * n; ++i) {
            if (id[i] == -1) dfs(i);
        }
        for (int i = 0; i < n; ++i) {
            if (comp[i << 1] == comp[(i << 1) ^ 1]) {
                return false;
            }
            ans[i] = (comp[(i << 1) ^ 1] < comp[i << 1]);
        }
        return true;
    }
};

}  // namespace

bool solve_2sat(size_t num_vars,
                size_t num_clauses,
                const int32_t* x,
                const uint8_t* ex,
                const int32_t* y,
                const uint8_t* ey,
                uint8_t* out_ans) {
    if (num_vars == 0) return true;
    TwoSAT ts(static_cast<int>(num_vars));
    for (size_t i = 0; i < num_clauses; ++i) {
        ts.add_or(x[i], ex[i], y[i], ey[i]);
    }
    if (!ts.solve()) return false;
    for (size_t i = 0; i < num_vars; ++i) {
        out_ans[i] = static_cast<uint8_t>(ts.ans[i]);
    }
    return true;
}

}  // namespace TASK_NS
