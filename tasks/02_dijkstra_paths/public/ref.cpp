#include "interface.hpp"

#include <algorithm>
#include <functional>
#include <queue>
#include <utility>
#include <vector>

namespace TASK_NS {

namespace {

constexpr int64_t INF_DIST = 2000000000000000000LL;

std::vector<int64_t> dijkstra_single(
    int s, const std::vector<std::vector<std::pair<int, int64_t>>>& al) {
    int n = static_cast<int>(al.size());
    std::vector<int64_t> dist(n, INF_DIST);
    dist[s] = 0;
    using P = std::pair<int64_t, int>;
    std::priority_queue<P, std::vector<P>, std::greater<P>> pq;
    pq.push({0, s});
    while (!pq.empty()) {
        auto [d, u] = pq.top();
        pq.pop();
        if (d != dist[u]) continue;
        for (auto [v, w] : al[u]) {
            if (dist[v] > dist[u] + w) {
                dist[v] = dist[u] + w;
                pq.push({dist[v], v});
            }
        }
    }
    return dist;
}

}  // namespace

void solve_dijkstra_multi(size_t n, size_t m, const int32_t* u,
                          const int32_t* v, const int64_t* w,
                          const int32_t* sources, size_t k, int64_t* out_dist) {
    if (n == 0 || k == 0) return;
    std::vector<std::vector<std::pair<int, int64_t>>> al(n);
    for (size_t i = 0; i < m; ++i) {
        al[u[i]].push_back({v[i], w[i]});
    }
    for (size_t si = 0; si < k; ++si) {
        auto dist = dijkstra_single(sources[si], al);
        std::copy(dist.begin(), dist.end(), out_dist + si * n);
    }
}

}  // namespace TASK_NS
