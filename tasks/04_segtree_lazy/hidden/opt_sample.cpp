#include "interface.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace TASK_NS {

struct Context {
    static constexpr int B_SHIFT = 6;
    static constexpr int B = 1 << B_SHIFT;  // 64 elements (512 B)
    static constexpr int B_MASK = B - 1;

    struct Node {
        int64_t sum;
        int64_t lazy;
        uint8_t state;  // 0 = none, 1 = add, 2 = assign
    };

    int n = 0;
    int nb = 0;
    int size = 1;
    int h = 0;
    int64_t* a = nullptr;  // nb * B (padded with 0 on tail)
    Node* t = nullptr;     // 2 * size

    Context(const int64_t* init, size_t len) : n(static_cast<int>(len)) {
        if (n <= 0) return;
        nb = (n + B - 1) >> B_SHIFT;
        size = 1;
        h = 0;
        while (size < nb) {
            size <<= 1;
            ++h;
        }
        const size_t total_a = static_cast<size_t>(nb) << B_SHIFT;
        a = new int64_t[total_a];
        std::memcpy(a, init, static_cast<size_t>(n) * sizeof(int64_t));
        if (static_cast<size_t>(n) < total_a) {
            std::memset(a + n, 0, (total_a - static_cast<size_t>(n)) * sizeof(int64_t));
        }
        t = new Node[static_cast<size_t>(2) * size];
        std::memset(t, 0, static_cast<size_t>(2) * size * sizeof(Node));
        for (int b = 0; b < nb; ++b) {
            int64_t s = 0;
            const int64_t* p = a + (static_cast<size_t>(b) << B_SHIFT);
            for (int i = 0; i < B; ++i) s += p[i];
            t[size + b].sum = s;
        }
        for (int i = size - 1; i > 0; --i) {
            t[i].sum = t[i << 1].sum + t[(i << 1) | 1].sum;
        }
    }

    ~Context() {
        delete[] a;
        delete[] t;
    }

    inline void apply_assign_node(int v, int64_t len_elems, int64_t val) noexcept {
        t[v].sum = val * len_elems;
        t[v].lazy = val;
        t[v].state = 2;
    }

    inline void apply_add_node(int v, int64_t len_elems, int64_t val) noexcept {
        t[v].sum += val * len_elems;
        if (t[v].state == 0) {
            t[v].lazy = val;
            t[v].state = 1;
        } else {
            t[v].lazy += val;
        }
    }

    inline void push_node(int v, int64_t half_elems) noexcept {
        uint8_t st = t[v].state;
        int64_t val = t[v].lazy;
        int lc = v << 1;
        int rc = lc | 1;
        int64_t s = val * half_elems;
        if (st == 2) {
            t[lc] = Node{s, val, 2};
            t[rc] = Node{s, val, 2};
        } else {
            t[lc].sum += s;
            if (t[lc].state == 0) { t[lc].lazy = val; t[lc].state = 1; }
            else { t[lc].lazy += val; }
            t[rc].sum += s;
            if (t[rc].state == 0) { t[rc].lazy = val; t[rc].state = 1; }
            else { t[rc].lazy += val; }
        }
        t[v].state = 0;
    }

    inline void push_path(int p) noexcept {
        for (int s = h; s > 0; --s) {
            int v = p >> s;
            if (t[v].state != 0) push_node(v, static_cast<int64_t>(B) << (s - 1));
        }
    }

    inline void pull_path(int p) noexcept {
        for (p >>= 1; p > 0; p >>= 1) {
            t[p].sum = t[p << 1].sum + t[(p << 1) | 1].sum;
        }
    }

    // Assumes ancestors of (size + b) are already clean. Updates only leaf node + a[b*B..].
    inline void update_partial_leaf(int b, int l, int r, int64_t val, bool is_assign) noexcept {
        Node& nd = t[size + b];
        int64_t* p = a + (static_cast<size_t>(b) << B_SHIFT);
        uint8_t st = nd.state;
        int64_t tag = nd.lazy;
        int cnt = r - l + 1;
        if (st == 2) {
            // Write-only materialize: zero reads from a!
            for (int i = 0; i < l; ++i) p[i] = tag;
            int64_t inside = is_assign ? val : (tag + val);
            for (int i = l; i <= r; ++i) p[i] = inside;
            for (int i = r + 1; i < B; ++i) p[i] = tag;
            nd.sum = tag * (B - cnt) + inside * cnt;
            nd.state = 0;
            return;
        }
        if (st == 1) {
            if (is_assign) {
                int64_t s = val * cnt;
                for (int i = 0; i < l; ++i) { p[i] += tag; s += p[i]; }
                for (int i = l; i <= r; ++i) p[i] = val;
                for (int i = r + 1; i < B; ++i) { p[i] += tag; s += p[i]; }
                nd.sum = s;
            } else {
                int64_t inside = tag + val;
                for (int i = 0; i < l; ++i) p[i] += tag;
                for (int i = l; i <= r; ++i) p[i] += inside;
                for (int i = r + 1; i < B; ++i) p[i] += tag;
                nd.sum += val * cnt;
            }
            nd.state = 0;
            return;
        }
        if (is_assign) {
            int64_t old_s = 0;
            for (int i = l; i <= r; ++i) { old_s += p[i]; p[i] = val; }
            nd.sum += val * cnt - old_s;
        } else {
            for (int i = l; i <= r; ++i) p[i] += val;
            nd.sum += val * cnt;
        }
    }

    inline void update_range(int32_t l0, int32_t r0, int64_t val, bool is_assign) noexcept {
        if (n == 0 || l0 > r0) return;
        int bl = l0 >> B_SHIFT, il = l0 & B_MASK;
        int br = r0 >> B_SHIFT, ir = r0 & B_MASK;
        if (bl == br) {
            int node = size + bl;
            push_path(node);
            if (il == 0 && ir == B_MASK) {
                if (is_assign) apply_assign_node(node, B, val);
                else apply_add_node(node, B, val);
            } else {
                update_partial_leaf(bl, il, ir, val, is_assign);
            }
            pull_path(node);
            return;
        }
        int pl = size + bl;
        int pr = size + br;
        push_path(pl);
        push_path(pr);
        int bl_full = bl, br_full = br;
        if (il != 0) { update_partial_leaf(bl, il, B_MASK, val, is_assign); ++bl_full; }
        if (ir != B_MASK) { update_partial_leaf(br, 0, ir, val, is_assign); --br_full; }
        if (bl_full <= br_full) {
            int L = size + bl_full;
            int R = size + br_full;
            if (L != pl && ((L ^ pl) >> 1)) push_path(L);
            if (R != pr && ((R ^ pr) >> 1)) push_path(R);
            int l = L, r = R;
            int64_t len_elems = B;
            if (is_assign) {
                while (l <= r) {
                    if (l & 1) apply_assign_node(l++, len_elems, val);
                    if (!(r & 1)) apply_assign_node(r--, len_elems, val);
                    l >>= 1; r >>= 1; len_elems <<= 1;
                }
            } else {
                while (l <= r) {
                    if (l & 1) apply_add_node(l++, len_elems, val);
                    if (!(r & 1)) apply_add_node(r--, len_elems, val);
                    l >>= 1; r >>= 1; len_elems <<= 1;
                }
            }
            if (bl_full != bl) pull_path(pl);
            int L0 = L >> __builtin_ctz(L);
            if (L0 > 1 && (bl_full == bl || (L0 >> 1) != (pl >> 1))) pull_path(L0);
            if (br_full != br) pull_path(pr);
            int R0 = ((R + 1) >> __builtin_ctz(R + 1)) - 1;
            if (R0 > 1 && (br_full == br || (R0 >> 1) != (pr >> 1))) pull_path(R0);
        } else {
            pull_path(pl);
            pull_path(pr);
        }
    }

    inline int64_t sum_partial_leaf(int b, int l, int r) noexcept {
        const Node& nd = t[size + b];
        int cnt = r - l + 1;
        if (nd.state == 2) return nd.lazy * cnt;
        const int64_t* p = a + (static_cast<size_t>(b) << B_SHIFT);
        int64_t s = 0;
        for (int i = l; i <= r; ++i) s += p[i];
        if (nd.state == 1) s += nd.lazy * cnt;
        return s;
    }

    inline int64_t range_sum(int32_t l0, int32_t r0) noexcept {
        if (n == 0 || l0 > r0) return 0;
        int bl = l0 >> B_SHIFT, il = l0 & B_MASK;
        int br = r0 >> B_SHIFT, ir = r0 & B_MASK;
        if (bl == br) {
            int node = size + bl;
            push_path(node);
            if (il == 0 && ir == B_MASK) return t[node].sum;
            return sum_partial_leaf(bl, il, ir);
        }
        int pl = size + bl;
        int pr = size + br;
        push_path(pl);
        push_path(pr);
        int64_t res = 0;
        int bl_full = bl, br_full = br;
        if (il != 0) { res += sum_partial_leaf(bl, il, B_MASK); ++bl_full; }
        if (ir != B_MASK) { res += sum_partial_leaf(br, 0, ir); --br_full; }
        if (bl_full <= br_full) {
            int L = size + bl_full;
            int R = size + br_full;
            if (L != pl && ((L ^ pl) >> 1)) push_path(L);
            if (R != pr && ((R ^ pr) >> 1)) push_path(R);
            for (int l = L, r = R; l <= r; l >>= 1, r >>= 1) {
                if (l & 1) res += t[l++].sum;
                if (!(r & 1)) res += t[r--].sum;
            }
        }
        return res;
    }

    inline int64_t findx(int64_t x) noexcept {
        if (n == 0 || t[1].sum <= x) return n;
        int v = 1;
        int64_t half_elems = static_cast<int64_t>(B) * (size >> 1);
        while (v < size) {
            if (t[v].state != 0) push_node(v, half_elems);
            int lc = v << 1;
            int64_t lv = t[lc].sum;
            if (lv > x) v = lc;
            else { x -= lv; v = lc | 1; }
            half_elems >>= 1;
        }
        int b = v - size;
        const Node& nd = t[v];
        int64_t base = static_cast<int64_t>(b) << B_SHIFT;
        if (nd.state == 2) {
            if (x < 0) return base;
            int64_t val = nd.lazy;
            return base + ((val > 0) ? (x / val) : B);
        }
        const int64_t* p = a + base;
        int64_t add = (nd.state == 1) ? nd.lazy : 0;
        int64_t pref = 0;
        if (add == 0) {
            for (int i = 0; i < B; i += 4) {
                int64_t s4 = (p[i] + p[i + 1]) + (p[i + 2] + p[i + 3]);
                if (pref + s4 <= x) { pref += s4; continue; }
                for (int j = i; j < i + 4; ++j) {
                    pref += p[j];
                    if (pref > x) return base + j;
                }
            }
        } else {
            int64_t add4 = add * 4;
            for (int i = 0; i < B; i += 4) {
                int64_t s4 = (p[i] + p[i + 1]) + (p[i + 2] + p[i + 3]) + add4;
                if (pref + s4 <= x) { pref += s4; continue; }
                for (int j = i; j < i + 4; ++j) {
                    pref += p[j] + add;
                    if (pref > x) return base + j;
                }
            }
        }
        return n;
    }
};

Context* create(const int64_t* a, size_t n) {
    if (n == 0) return nullptr;
    return new Context(a, n);
}

int64_t apply_op(Context* ctx, uint32_t op, int32_t l, int32_t r, int64_t x) {
    if (!ctx) return 0;
    switch (op) {
        case 0: ctx->update_range(l, r, x, true); return 0;
        case 1: if (x != 0) ctx->update_range(l, r, x, false); return 0;
        case 2: return ctx->range_sum(l, r);
        case 3: return ctx->findx(x);
        default: return 0;
    }
}

void destroy(Context* ctx) {
    delete ctx;
}

}  // namespace TASK_NS
