#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#define TASK_NS ref
#include "interface.hpp"
#undef TASK_NS

#define TASK_NS cand
#include "interface.hpp"
#undef TASK_NS

namespace {

struct SplitMix64 {
    uint64_t s;
    explicit SplitMix64(uint64_t seed) : s(seed) {}
    uint64_t next() {
        uint64_t z = (s += 0x9e3779b97f4a7c15ULL);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        return z ^ (z >> 31);
    }
    uint64_t bounded(uint64_t n) { return n ? (next() % n) : 0; }
};

int32_t brute_lcp(const std::string& s, int i, int j) {
    int n = static_cast<int>(s.size()), h = 0;
    while (i + h < n && j + h < n && s[i + h] == s[j + h]) ++h;
    return h;
}

int32_t brute_cmp(const std::string& s, int l1, int r1, int l2, int r2) {
    int len1 = r1 - l1 + 1, len2 = r2 - l2 + 1;
    int m = std::min(len1, len2);
    for (int k = 0; k < m; ++k) {
        auto a = static_cast<unsigned char>(s[l1 + k]);
        auto b = static_cast<unsigned char>(s[l2 + k]);
        if (a != b) return a < b ? -1 : 1;
    }
    return len1 < len2 ? -1 : (len1 > len2 ? 1 : 0);
}

void check_string(const char* name, const std::string& s, SplitMix64& rng) {
    size_t n = s.size();
    std::vector<int32_t> rsa(n), rlcp(n), csa(n), clcp(n);
    auto* rc = ref::create(n ? s.data() : nullptr, n, n ? rsa.data() : nullptr, n ? rlcp.data() : nullptr);
    auto* cc = cand::create(n ? s.data() : nullptr, n, n ? csa.data() : nullptr, n ? clcp.data() : nullptr);

    if (rsa != csa || rlcp != clcp) {
        std::fprintf(stderr, "FAIL [%s] SA/LCP mismatch n=%zu\n", name, n);
        std::abort();
    }
    if (n > 0) {
        if (rlcp[n - 1] != 0) std::abort();
        for (size_t i = 0; i + 1 < n; ++i) {
            if (brute_cmp(s, csa[i], (int)n - 1, csa[i + 1], (int)n - 1) >= 0 ||
                clcp[i] != brute_lcp(s, csa[i], csa[i + 1])) {
                std::fprintf(stderr, "FAIL [%s] SA/LCP invariant i=%zu\n", name, i);
                std::abort();
            }
        }
        int q = (n <= 16) ? (int)(n * n) : 80;
        for (int t = 0; t < q; ++t) {
            int i = (int)rng.bounded(n), j = (int)rng.bounded(n);
            int32_t exp = brute_lcp(s, i, j);
            if (ref::query_lcp(rc, i, j) != exp || cand::query_lcp(cc, i, j) != exp) {
                std::fprintf(stderr, "FAIL [%s] query_lcp(%d,%d)\n", name, i, j);
                std::abort();
            }
            int l1 = (int)rng.bounded(n), r1 = l1 + (int)rng.bounded(n - l1);
            int l2 = (int)rng.bounded(n), r2 = l2 + (int)rng.bounded(n - l2);
            int32_t ec = brute_cmp(s, l1, r1, l2, r2);
            if (ref::compare_substrings(rc, l1, r1, l2, r2) != ec ||
                cand::compare_substrings(cc, l1, r1, l2, r2) != ec) {
                std::fprintf(stderr, "FAIL [%s] cmp_sub\n", name);
                std::abort();
            }
        }
    }
    ref::destroy(rc);
    cand::destroy(cc);
}

}  // namespace

int main() {
    SplitMix64 rng(0xCAFEBABE10101010ULL);
    check_string("empty", "", rng);
    check_string("single", "z", rng);
    check_string("banana", "banana", rng);
    check_string("all_a", std::string(64, 'a'), rng);
    std::string raw("\x00\xff\x00\x80\x7f\x01\xff\x00", 8);
    check_string("raw_bytes", raw, rng);
    for (int tc = 0; tc < 30; ++tc) {
        size_t n = 1 + rng.bounded(60);
        int alpha = (tc % 3 == 0) ? 2 : (tc % 3 == 1 ? 3 : 26);
        std::string s(n, 'a');
        for (char& ch : s) ch = static_cast<char>('a' + rng.bounded(alpha));
        check_string("rand", s, rng);
    }
    cand::destroy(nullptr);
    ref::destroy(nullptr);
    std::printf("dev_verify PASS\n");
    return 0;
}
