#include "interface.hpp"

#include <algorithm>
#include <queue>
#include <vector>

namespace TASK_NS {

namespace {

struct AhoCorasick {
    static constexpr int ALPHA = 26;

    struct Node {
        int go[ALPHA];
        int fail = 0;
        int exit = -1;
        int end_cnt = 0;
        int cnt = 0;  // total patterns ending along suffix chain
        std::vector<int> ids;
        Node() { std::fill(go, go + ALPHA, -1); }
    };

    std::vector<Node> t;
    std::vector<int> order;  // BFS order starting at root 0

    explicit AhoCorasick(size_t reserve_nodes = 1) {
        t.reserve(reserve_nodes);
        t.push_back(Node());
    }

    int add_word(const char* s, size_t len, int id = -1) {
        int v = 0;
        for (size_t i = 0; i < len; ++i) {
            int c = static_cast<unsigned char>(s[i]) - 'a';
            if (t[v].go[c] == -1) {
                t[v].go[c] = static_cast<int>(t.size());
                t.push_back(Node());
            }
            v = t[v].go[c];
        }
        t[v].end_cnt++;
        if (id != -1) t[v].ids.push_back(id);
        return v;
    }

    void build() {
        order.clear();
        order.reserve(t.size());
        std::queue<int> q;
        t[0].fail = 0;
        t[0].exit = -1;
        t[0].cnt = t[0].end_cnt;
        order.push_back(0);
        for (int c = 0; c < ALPHA; ++c) {
            int u = t[0].go[c];
            if (u != -1) {
                t[u].fail = 0;
                q.push(u);
            } else {
                t[0].go[c] = 0;
            }
        }
        while (!q.empty()) {
            int v = q.front();
            q.pop();
            order.push_back(v);
            int f = t[v].fail;
            t[v].cnt = t[v].end_cnt + t[f].cnt;
            t[v].exit = (t[f].end_cnt > 0 ? f : t[f].exit);
            for (int c = 0; c < ALPHA; ++c) {
                int u = t[v].go[c];
                if (u != -1) {
                    t[u].fail = t[f].go[c];
                    q.push(u);
                } else {
                    t[v].go[c] = t[f].go[c];
                }
            }
        }
    }

    int64_t count_matches(const char* text, size_t len) const {
        int64_t res = 0;
        int v = 0;
        for (size_t i = 0; i < len; ++i) {
            int c = static_cast<unsigned char>(text[i]) - 'a';
            v = t[v].go[c];
            res += t[v].cnt;
        }
        return res;
    }
};

}  // namespace

struct Context {
    AhoCorasick ac;
    bool has_pats = false;

    explicit Context(size_t reserve_nodes) : ac(reserve_nodes) {}
};

Context* create(const char* pat_blob, const uint32_t* offsets,
                const uint32_t* lengths, size_t num_pats) {
    if (num_pats == 0) {
        return new Context(1);
    }
    size_t total_len = 0;
    for (size_t i = 0; i < num_pats; ++i) {
        total_len += lengths[i];
    }
    auto* ctx = new Context(total_len + 1);
    ctx->has_pats = true;
    for (size_t i = 0; i < num_pats; ++i) {
        const char* p = (lengths[i] > 0) ? (pat_blob + offsets[i]) : nullptr;
        ctx->ac.add_word(p, lengths[i], static_cast<int>(i));
    }
    ctx->ac.build();
    return ctx;
}

int64_t count_matches(const Context* ctx, const char* text, size_t len) {
    if (!ctx || !ctx->has_pats || len == 0) return 0;
    return ctx->ac.count_matches(text, len);
}

void destroy(Context* ctx) {
    delete ctx;
}

}  // namespace TASK_NS
