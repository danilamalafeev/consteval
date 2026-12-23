#include "interface.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace TASK_NS {
namespace {

using ll = int64_t;
using std::vector;

static constexpr ll LLMAX = std::numeric_limits<ll>::max();

// Lazy SegTree (assign, add, sum, findx), O(log N), 0-idx.
struct LazySegTree {
    static constexpr ll NOOP = LLMAX / 2;

    struct Node {
        ll val = 0;
        ll add = 0;
        ll ass = NOOP;
    };

    int n;
    vector<Node> stree;

    LazySegTree(const ll* a, int n) : n(n), stree(n > 0 ? 4 * static_cast<size_t>(n) : 0) {
        if (n > 0) build(0, 0, n - 1, a);
    }

    void build(int v, int tl, int tr, const ll* a) {
        if (tl == tr) {
            stree[v].val = a[tl];
        } else {
            int mid = (tl + tr) / 2;
            build(v * 2 + 1, tl, mid, a);
            build(v * 2 + 2, mid + 1, tr, a);
            stree[v].val = stree[v * 2 + 1].val
                         + stree[v * 2 + 2].val;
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
        if ((stree[v].add == 0 && stree[v].ass == NOOP) ||
            tl == tr) {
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

    void assign(int v, int tl, int tr, int l, int r, ll val) {
        if (tr < l || r < tl) return;
        if (l <= tl && tr <= r) {
            apply_ass(stree[v], val, tl, tr);
        } else {
            propagate(v, tl, tr);
            int mid = (tl + tr) / 2;
            if (l <= mid) {
                assign(v * 2 + 1, tl, mid, l, r, val);
            }
            if (r > mid) {
                assign(v * 2 + 2, mid + 1, tr, l, r, val);
            }
            stree[v].val = stree[v * 2 + 1].val
                         + stree[v * 2 + 2].val;
        }
    }

    void addition(int v, int tl, int tr, int l, int r, ll val) {
        if (tr < l || r < tl) return;
        if (l <= tl && tr <= r) {
            apply_add(stree[v], val, tl, tr);
        } else {
            propagate(v, tl, tr);
            int mid = (tl + tr) / 2;
            if (l <= mid) {
                addition(v * 2 + 1, tl, mid, l, r, val);
            }
            if (r > mid) {
                addition(v * 2 + 2, mid + 1, tr, l, r, val);
            }
            stree[v].val = stree[v * 2 + 1].val
                         + stree[v * 2 + 2].val;
        }
    }

    ll query(int v, int tl, int tr, int l, int r) {
        if (tr < l || r < tl) return 0;
        if (l <= tl && tr <= r) return stree[v].val;
        propagate(v, tl, tr);
        int mid = (tl + tr) / 2;
        return query(v * 2 + 1, tl, mid, l, r)
             + query(v * 2 + 2, mid + 1, tr, l, r);
    }

    // 0-based index of x-th unit sum (elements >= 0)
    int findx(int v, int tl, int tr, ll x) {
        if (tl == tr) return tl;
        propagate(v, tl, tr);
        int mid = (tl + tr) / 2;
        ll left = stree[v * 2 + 1].val;
        if (left > x) return findx(v * 2 + 1, tl, mid, x);
        return findx(v * 2 + 2, mid + 1, tr, x - left);
    }

    void assign(int l, int r, ll val) {
        if (n == 0 || l > r) return;
        assign(0, 0, n - 1, l, r, val);
    }
    void addition(int l, int r, ll val) {
        if (n == 0 || l > r) return;
        addition(0, 0, n - 1, l, r, val);
    }
    ll query(int l, int r) {
        if (n == 0 || l > r) return 0;
        return query(0, 0, n - 1, l, r);
    }
    int findx(ll x) {
        if (n == 0 || stree[0].val <= x) return n;
        return findx(0, 0, n - 1, x);
    }
};

}  // namespace

struct Context {
    LazySegTree st;
    Context(const int64_t* a, size_t n) : st(a, static_cast<int>(n)) {}
};

Context* create(const int64_t* a, size_t n) {
    return new Context(a, n);
}

int64_t apply_op(Context* ctx, uint32_t op, int32_t l, int32_t r, int64_t x) {
    if (!ctx) return 0;
    if (op == 0) {
        ctx->st.assign(l, r, x);
        return 0;
    }
    if (op == 1) {
        ctx->st.addition(l, r, x);
        return 0;
    }
    if (op == 2) {
        return ctx->st.query(l, r);
    }
    if (op == 3) {
        return ctx->st.findx(x);
    }
    return 0;
}

void destroy(Context* ctx) {
    delete ctx;
}

}  // namespace TASK_NS
