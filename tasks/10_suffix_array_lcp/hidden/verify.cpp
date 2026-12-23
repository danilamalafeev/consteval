#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "common/rng.hpp"

#define TASK_NS ref
#include "interface.hpp"
#undef TASK_NS

#define TASK_NS cand
#include "interface.hpp"
#undef TASK_NS

namespace {

int32_t brute_lcp(const char* s, int n, int i, int j) {
    int h = 0;
    while (i + h < n && j + h < n && s[i + h] == s[j + h]) ++h;
    return h;
}

int32_t brute_cmp(const char* s, int l1, int r1, int l2, int r2) {
    int len1 = r1 - l1 + 1, len2 = r2 - l2 + 1;
    int m = std::min(len1, len2);
    for (int k = 0; k < m; ++k) {
        auto a = static_cast<unsigned char>(s[l1 + k]);
        auto b = static_cast<unsigned char>(s[l2 + k]);
        if (a != b) return a < b ? -1 : 1;
    }
    return len1 < len2 ? -1 : (len1 > len2 ? 1 : 0);
}

void check_exact(const char* tag, const std::string& s,
                 bench_rng::Xoshiro256ss& rng, bool all_pairs) {
    size_t n = s.size();
    char* hs = n ? new char[n] : nullptr;
    if (hs) std::memcpy(hs, s.data(), n);
    int32_t* rsa = n ? new int32_t[n] : nullptr;
    int32_t* rlcp = n ? new int32_t[n] : nullptr;
    int32_t* csa = n ? new int32_t[n] : nullptr;
    int32_t* clcp = n ? new int32_t[n] : nullptr;

    ref::Context* rc = ref::create(hs, n, rsa, rlcp);
    cand::Context* cc = cand::create(hs, n, csa, clcp);

    if (n > 0) {
        int ni = static_cast<int>(n);
        if (std::memcmp(rsa, csa, n * sizeof(int32_t)) != 0 ||
            std::memcmp(rlcp, clcp, n * sizeof(int32_t)) != 0 ||
            rlcp[n - 1] != 0 || clcp[n - 1] != 0) {
            std::fprintf(stderr, "FAIL [%s] sa/lcp mismatch n=%zu\n", tag, n);
            std::abort();
        }
        std::vector<int> seen(n, 0);
        for (size_t i = 0; i < n; ++i) {
            if (csa[i] < 0 || csa[i] >= ni || seen[csa[i]]) {
                std::fprintf(stderr, "FAIL [%s] bad permutation n=%zu\n", tag, n);
                std::abort();
            }
            seen[csa[i]] = 1;
            if (i + 1 < n) {
                if (brute_cmp(hs, csa[i], ni - 1, csa[i + 1], ni - 1) >= 0 ||
                    clcp[i] != brute_lcp(hs, ni, csa[i], csa[i + 1])) {
                    std::fprintf(stderr, "FAIL [%s] sa/lcp invariant n=%zu\n", tag, n);
                    std::abort();
                }
            }
        }
        if (all_pairs) {
            for (int i = 0; i < ni; ++i) {
                for (int j = 0; j < ni; ++j) {
                    int32_t exp = brute_lcp(hs, ni, i, j);
                    if (ref::query_lcp(rc, i, j) != exp ||
                        cand::query_lcp(cc, i, j) != exp) {
                        std::fprintf(stderr, "FAIL [%s] lcp(%d,%d) n=%zu\n", tag, i, j, n);
                        std::abort();
                    }
                }
            }
            int qc = std::min(24, ni * 2);
            for (int q = 0; q < qc; ++q) {
                int l1 = static_cast<int>(rng.bounded(n));
                int r1 = l1 + static_cast<int>(rng.bounded(n - l1));
                int l2 = static_cast<int>(rng.bounded(n));
                int r2 = l2 + static_cast<int>(rng.bounded(n - l2));
                int32_t ec = brute_cmp(hs, l1, r1, l2, r2);
                if (ref::compare_substrings(rc, l1, r1, l2, r2) != ec ||
                    cand::compare_substrings(cc, l1, r1, l2, r2) != ec) {
                    std::fprintf(stderr, "FAIL [%s] cmp_sub n=%zu\n", tag, n);
                    std::abort();
                }
            }
        } else {
            for (int q = 0; q < 120; ++q) {
                int i = static_cast<int>(rng.bounded(n));
                int j = static_cast<int>(rng.bounded(n));
                int32_t exp = brute_lcp(hs, ni, i, j);
                if (ref::query_lcp(rc, i, j) != exp ||
                    cand::query_lcp(cc, i, j) != exp) {
                    std::fprintf(stderr, "FAIL [%s] lcp(%d,%d) n=%zu\n", tag, i, j, n);
                    std::abort();
                }
                int l1 = static_cast<int>(rng.bounded(n));
                int r1 = l1 + static_cast<int>(rng.bounded(n - l1));
                int l2 = static_cast<int>(rng.bounded(n));
                int r2 = l2 + static_cast<int>(rng.bounded(n - l2));
                int32_t ec = brute_cmp(hs, l1, r1, l2, r2);
                if (ref::compare_substrings(rc, l1, r1, l2, r2) != ec ||
                    cand::compare_substrings(cc, l1, r1, l2, r2) != ec) {
                    std::fprintf(stderr, "FAIL [%s] cmp_sub n=%zu\n", tag, n);
                    std::abort();
                }
            }
        }
    }
    ref::destroy(rc);
    cand::destroy(cc);
    delete[] hs;
    delete[] rsa;
    delete[] rlcp;
    delete[] csa;
    delete[] clcp;
}

std::string thue_morse(size_t n) {
    std::string s(n, 'a');
    for (size_t i = 0; i < n; ++i)
        s[i] = (__builtin_popcountll(i) & 1) ? 'b' : 'a';
    return s;
}

std::string fib_word(size_t n) {
    if (n == 0) return "";
    std::string a = "a", b = "b";
    while (b.size() < n) {
        std::string c = b + a;
        a.swap(b);
        b.swap(c);
    }
    b.resize(n);
    return b;
}

void test_exhaustive(bench_rng::Xoshiro256ss& rng) {
    for (int len = 1; len <= 12; ++len) {
        std::string s(len, 'a');
        int total = 1 << len;
        for (int mask = 0; mask < total; ++mask) {
            for (int i = 0; i < len; ++i)
                s[i] = ((mask >> i) & 1) ? 'b' : 'a';
            check_exact("bin_all", s, rng, len <= 6);
        }
    }
    for (int len = 1; len <= 8; ++len) {
        std::string s(len, 'a');
        int total = 1;
        for (int i = 0; i < len; ++i) total *= 3;
        for (int code = 0; code < total; ++code) {
            int x = code;
            for (int i = 0; i < len; ++i) {
                s[i] = static_cast<char>('a' + (x % 3));
                x /= 3;
            }
            check_exact("tri_all", s, rng, len <= 5);
        }
    }
}

void test_antitests_stress_aba(bench_rng::Xoshiro256ss& rng) {
    const size_t lens[] = {0, 1, 2, 7, 8, 9, 15, 16, 17, 31, 32, 33, 63, 64, 65, 127, 128, 129};
    for (size_t n : lens) {
        check_exact("anti_aaa", std::string(n, 'a'), rng, false);
        check_exact("anti_tm", thue_morse(n), rng, false);
        check_exact("anti_fib", fib_word(n), rng, false);
        std::string raw(n, '\0');
        for (size_t i = 0; i < n; ++i) raw[i] = static_cast<char>((i * 73 + 255) & 255);
        check_exact("anti_raw", raw, rng, false);
    }
    for (int tc = 0; tc < 60; ++tc) {
        size_t n = 1 + rng.bounded(350);
        std::string s(n, '\0');
        int mode = tc % 4;
        for (size_t i = 0; i < n; ++i) {
            if (mode == 0) s[i] = static_cast<char>('a' + rng.bounded(2));
            else if (mode == 1) s[i] = static_cast<char>('a' + rng.bounded(3));
            else if (mode == 2) s[i] = static_cast<char>('a' + rng.bounded(26));
            else s[i] = static_cast<char>(rng.bounded(256));
        }
        check_exact("stress", s, rng, false);
    }
    std::string a = "abacabaabacaba", b(20, 'z');
    b[0] = '\0'; b[19] = '\xff';
    std::vector<int32_t> sa1(a.size()), l1(a.size()), sb(b.size()), lb(b.size()), sa2(a.size()), l2(a.size());
    auto* ca1 = cand::create(a.data(), a.size(), sa1.data(), l1.data());
    auto* cb = cand::create(b.data(), b.size(), sb.data(), lb.data());
    auto* ca2 = cand::create(a.data(), a.size(), sa2.data(), l2.data());
    if (sa1 != sa2 || l1 != l2 || cand::query_lcp(ca1, 0, 7) != 7 ||
        cand::query_lcp(ca2, 0, 7) != 7 || cand::compare_substrings(cb, 0, 1, 18, 19) != -1) {
        std::fprintf(stderr, "FAIL [lifecycle_aba]\n");
        std::abort();
    }
    cand::destroy(cb);
    cand::destroy(ca1);
    cand::destroy(ca2);
    cand::destroy(nullptr);
    ref::destroy(nullptr);
}

}  // namespace

int main() {
    bench_rng::Xoshiro256ss rng(0x105A00105A1337ULL);
    test_exhaustive(rng);
    test_antitests_stress_aba(rng);
    std::printf("hidden verify PASS\n");
    return 0;
}
