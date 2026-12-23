#include "interface.hpp"

#include <limits>
#include <utility>
#include <vector>

namespace TASK_NS {

namespace {

using ll = long long;
constexpr ll LLMAX = std::numeric_limits<ll>::max();

// Adapted from teambook/content/trees/hld.hpp
struct HLD {
    int n, timer = 0;
    std::vector<int> par, dep, sz, heavy, head, tin, tout;

    HLD(int n, const std::vector<std::vector<int>>& al, int root = 0)
        : n(n), par(n, -1), dep(n, -1), sz(n, 0), heavy(n, -1),
          head(n, -1), tin(n, -1), tout(n, -1) {
        if (n == 0) return;
        auto dfs = [&](auto&& self, int u, int p) -> void {
            par[u] = p;
            dep[u] = (u == p ? 0 : dep[p] + 1);
            sz[u] = 1;
            int mx = 0;
            for (auto v : al[u]) {
                if (v == p) continue;
                self(self, v, u);
                sz[u] += sz[v];
                if (sz[v] > mx) {
                    mx = sz[v];
                    heavy[u] = v;
                }
            }
        };
        auto hld = [&](auto&& self, int u, int h) -> void {
            head[u] = h;
            tin[u] = timer++;
            if (heavy[u] != -1) self(self, heavy[u], h);
            for (int v : al[u]) {
                if (v == par[u] || v == heavy[u]) continue;
                self(self, v, v);
            }
            tout[u] = timer - 1;
        };
        dfs(dfs, root, root);
        hld(hld, root, root);
    }

    template <class Fn>
    void path(int u, int v, Fn fn, bool edge_mode = false) const {
        while (head[u] != head[v]) {
            if (dep[head[u]] < dep[head[v]]) std::swap(u, v);
            fn(tin[head[u]], tin[u]);
            u = par[head[u]];
        }
        if (dep[u] > dep[v]) std::swap(u, v);
        if (!edge_mode || u != v) {
            fn(tin[u] + (edge_mode ? 1 : 0), tin[v]);
        }
    }
};

// Adapted from teambook/content/data-structures/seg_tree_lazy.hpp
struct LazySegTree {
    static constexpr ll NOOP = LLMAX / 2;

    struct Node {
        ll val = 0;
        ll add = 0;
        ll ass = NOOP;
    };

    int n;
    std::vector<Node> stree;

    LazySegTree() : n(0) {}

    explicit LazySegTree(const std::vector<ll>& a)
        : n(static_cast<int>(a.size())), stree(static_cast<size_t>(4 * n)) {
        if (n > 0) build(0, 0, n - 1, a);
    }

    void build(int v, int tl, int tr, const std::vector<ll>& a) {
        if (tl == tr) {
            stree[v].val = a[tl];
        } else {
            int mid = (tl + tr) / 2;
            build(v * 2 + 1, tl, mid, a);
            build(v * 2 + 2, mid + 1, tr, a);
            stree[v].val = stree[v * 2 + 1].val + stree[v * 2 + 2].val;
        }
    }

    static void apply_ass(Node& node, ll val, int tl, int tr) {
        if (val == NOOP) return;
        node.add = 0;
        node.ass = val;
        node.val = val * (tr - tl + 1);
    }

    static void apply_add(Node& node, ll val, int tl, int tr) {
        if (val == 0) return;
        if (node.ass != NOOP) node.ass += val;
        else node.add += val;
        node.val += val * (tr - tl + 1);
    }

    void propagate(int v, int tl, int tr) {
        if ((stree[v].add == 0 && stree[v].ass == NOOP) || tl == tr) {
            return;
        }
        int mid = (tl + tr) / 2;
        Node& l = stree[v * 2 + 1];
        Node& r = stree[v * 2 + 2];

        apply_ass(l, stree[v].ass, tl, mid);
        apply_ass(r, stree[v].ass, mid + 1, tr);
        stree[v].ass = NOOP;

        apply_add(l, stree[v].add, tl, mid);
        apply_add(r, stree[v].add, mid + 1, tr);
        stree[v].add = 0;
    }

    void addition(int v, int tl, int tr, int l, int r, ll val) {
        if (tr < l || r < tl) return;
        if (l <= tl && tr <= r) {
            apply_add(stree[v], val, tl, tr);
        } else {
            propagate(v, tl, tr);
            int mid = (tl + tr) / 2;
            if (l <= mid) addition(v * 2 + 1, tl, mid, l, r, val);
            if (r > mid) addition(v * 2 + 2, mid + 1, tr, l, r, val);
            stree[v].val = stree[v * 2 + 1].val + stree[v * 2 + 2].val;
        }
    }

    ll query(int v, int tl, int tr, int l, int r) {
        if (tr < l || r < tl) return 0;
        if (l <= tl && tr <= r) return stree[v].val;
        propagate(v, tl, tr);
        int mid = (tl + tr) / 2;
        return query(v * 2 + 1, tl, mid, l, r) +
               query(v * 2 + 2, mid + 1, tr, l, r);
    }

    void addition(int l, int r, ll val) { addition(0, 0, n - 1, l, r, val); }
    ll query(int l, int r) { return query(0, 0, n - 1, l, r); }
};

}  // namespace

struct Context {
    int n = 0;
    HLD hld;
    LazySegTree seg;

    Context() : n(0), hld(0, {}), seg() {}

    Context(size_t n_in, const int32_t* u, const int32_t* v, const int64_t* init_vals)
        : n(static_cast<int>(n_in)), hld(0, {}), seg() {
        if (n == 0) return;
        std::vector<std::vector<int>> al(n);
        for (int i = 0; i < n - 1; ++i) {
            al[u[i]].push_back(v[i]);
            al[v[i]].push_back(u[i]);
        }
        hld = HLD(n, al, 0);
        std::vector<ll> base(n, 0);
        for (int i = 0; i < n; ++i) {
            base[hld.tin[i]] = static_cast<ll>(init_vals[i]);
        }
        seg = LazySegTree(base);
    }
};

Context* create(size_t n, const int32_t* u, const int32_t* v, const int64_t* init_vals) {
    return new Context(n, u, v, init_vals);
}

int64_t apply_op(Context* ctx, uint32_t op, int32_t u, int32_t v, int64_t val) {
    if (!ctx || ctx->n == 0) return 0;
    switch (op) {
        case 0:
            ctx->hld.path(u, v, [&](int l, int r) {
                ctx->seg.addition(l, r, static_cast<ll>(val));
            });
            return 0;
        case 1:
            ctx->seg.addition(ctx->hld.tin[u], ctx->hld.tout[u], static_cast<ll>(val));
            return 0;
        case 2: {
            ll ans = 0;
            ctx->hld.path(u, v, [&](int l, int r) {
                ans += ctx->seg.query(l, r);
            });
            return static_cast<int64_t>(ans);
        }
        case 3:
            return static_cast<int64_t>(ctx->seg.query(ctx->hld.tin[u], ctx->hld.tout[u]));
        default:
            return 0;
    }
}

void destroy(Context* ctx) {
    delete ctx;
}

}  // namespace TASK_NS
