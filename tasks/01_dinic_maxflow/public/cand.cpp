#include "interface.hpp"

#include <algorithm>
#include <deque>
#include <limits>
#include <vector>

namespace TASK_NS {

struct Dinic {
    struct Edge {
        int to;
        int rev;
        int64_t cap;
    };

    int n;
    std::vector<std::vector<Edge>> al;
    std::vector<int> level;
    std::vector<int> ptr;

    explicit Dinic(int n_) : n(n_), al(n_), level(n_), ptr(n_) {}

    void add_edge(int u, int v, int64_t cap) {
        int ru = static_cast<int>(al[v].size()) + (u == v ? 1 : 0);
        int rv = static_cast<int>(al[u].size());
        al[u].push_back({v, ru, cap});
        al[v].push_back({u, rv, 0});
    }

    bool bfs(int s, int t) {
        std::fill(level.begin(), level.end(), -1);
        level[s] = 0;
        std::deque<int> dq;
        dq.push_back(s);
        while (!dq.empty()) {
            int u = dq.front();
            dq.pop_front();
            for (const auto& e : al[u]) {
                if (e.cap > 0 && level[e.to] == -1) {
                    level[e.to] = level[u] + 1;
                    dq.push_back(e.to);
                }
            }
        }
        return level[t] != -1;
    }

    int64_t dfs(int u, int t, int64_t pushed) {
        if (pushed == 0 || u == t) return pushed;
        for (int& cid = ptr[u]; cid < static_cast<int>(al[u].size()); ++cid) {
            auto& e = al[u][cid];
            if (e.cap > 0 && level[e.to] == level[u] + 1) {
                int64_t tr = dfs(e.to, t, std::min(pushed, e.cap));
                if (tr > 0) {
                    e.cap -= tr;
                    al[e.to][e.rev].cap += tr;
                    return tr;
                }
            }
        }
        return 0;
    }

    int64_t max_flow(int s, int t) {
        if (s == t) return 0;
        const int64_t INF = std::numeric_limits<int64_t>::max();
        int64_t flow = 0;
        while (bfs(s, t)) {
            std::fill(ptr.begin(), ptr.end(), 0);
            while (int64_t pushed = dfs(s, t, INF)) {
                flow += pushed;
            }
        }
        return flow;
    }

    std::vector<uint8_t> min_cut(int s) const {
        std::vector<uint8_t> vis(n, 0);
        std::deque<int> dq;
        vis[s] = 1;
        dq.push_back(s);
        while (!dq.empty()) {
            int u = dq.front();
            dq.pop_front();
            for (const auto& e : al[u]) {
                if (e.cap > 0 && !vis[e.to]) {
                    vis[e.to] = 1;
                    dq.push_back(e.to);
                }
            }
        }
        return vis;
    }
};

int64_t solve_maxflow_mincut(size_t n, size_t m, int32_t s, int32_t t,
                             const int32_t* u, const int32_t* v,
                             const int64_t* cap, uint8_t* out_cut) {
    if (n == 0) return 0;
    if (s == t) {
        if (out_cut) {
            std::fill(out_cut, out_cut + n, uint8_t{0});
            out_cut[s] = 1;
        }
        return 0;
    }
    Dinic d(static_cast<int>(n));
    for (size_t i = 0; i < m; ++i) {
        d.add_edge(u[i], v[i], cap[i]);
    }
    int64_t flow = d.max_flow(s, t);
    if (out_cut) {
        auto vis = d.min_cut(s);
        std::copy(vis.begin(), vis.end(), out_cut);
    }
    return flow;
}

}  // namespace TASK_NS
