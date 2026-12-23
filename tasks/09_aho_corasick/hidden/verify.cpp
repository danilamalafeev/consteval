#include <algorithm>
#include <cstdint>
#include <cstdio>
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

struct PatSet {
    std::vector<char> blob;
    std::vector<uint32_t> off, len;
    void add(const std::string& p) {
        off.push_back(static_cast<uint32_t>(blob.size()));
        len.push_back(static_cast<uint32_t>(p.size()));
        blob.insert(blob.end(), p.begin(), p.end());
    }
};

int64_t brute(const PatSet& ps, const std::string& text) {
    int64_t total = 0;
    for (size_t pos = 0; pos < text.size(); ++pos) {
        for (size_t i = 0; i < ps.len.size(); ++i) {
            uint32_t L = ps.len[i];
            if (L == 0) {
                total++;
            } else if (pos + 1 >= L &&
                       std::memcmp(text.data() + pos + 1 - L,
                                   ps.blob.data() + ps.off[i], L) == 0) {
                total++;
            }
        }
    }
    return total;
}

void check_exact(const char* tag, const PatSet& ps,
                 const std::vector<std::string>& texts) {
    size_t np = ps.len.size();
    char* hb = ps.blob.empty() ? nullptr : new char[ps.blob.size()];
    uint32_t* ho = np ? new uint32_t[np] : nullptr;
    uint32_t* hl = np ? new uint32_t[np] : nullptr;
    if (hb) std::memcpy(hb, ps.blob.data(), ps.blob.size());
    if (ho) std::memcpy(ho, ps.off.data(), np * sizeof(uint32_t));
    if (hl) std::memcpy(hl, ps.len.data(), np * sizeof(uint32_t));

    ref::Context* rc = ref::create(hb, ho, hl, np);
    cand::Context* cc = cand::create(hb, ho, hl, np);
    delete[] hb;
    delete[] ho;
    delete[] hl;

    for (const auto& t : texts) {
        char* ht = t.empty() ? nullptr : new char[t.size()];
        if (ht) std::memcpy(ht, t.data(), t.size());
        int64_t exp = brute(ps, t);
        int64_t rv = ref::count_matches(rc, ht, t.size());
        int64_t cv = cand::count_matches(cc, ht, t.size());
        delete[] ht;
        if (rv != exp || cv != exp) {
            std::fprintf(stderr, "FAIL [%s] n=%zu exp=%lld ref=%lld cand=%lld\n",
                         tag, t.size(), (long long)exp, (long long)rv,
                         (long long)cv);
            std::abort();
        }
    }
    ref::destroy(rc);
    cand::destroy(cc);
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

std::string rand_str(bench_rng::Xoshiro256ss& rng, size_t n, int alpha) {
    std::string s(n, 'a');
    for (size_t i = 0; i < n; ++i)
        s[i] = static_cast<char>('a' + rng.bounded(alpha));
    return s;
}

void test_exhaustive_small() {
    std::vector<std::string> base = {"a", "b", "aa", "ab", "ba", "bb", "aba", "bab"};
    for (int mask = 0; mask < (1 << 8); ++mask) {
        PatSet ps;
        for (int i = 0; i < 8; ++i) {
            if (mask & (1 << i)) {
                ps.add(base[i]);
                if ((mask & 1) && i == 2) ps.add(base[i]);  // duplicate
            }
        }
        check_exact("small_mask", ps, {"", "a", "b", "aa", "aba", "abba", "babab", "c"});
    }
    PatSet ep;
    ep.add("");
    check_exact("single_empty_pat", ep, {"", "a", "ab", "xyz"});
    ep.add("");
    ep.add("a");
    ep.add("a");
    check_exact("multi_empty_dup", ep, {"", "a", "aa", "bab"});
    PatSet non_null;
    non_null.add("abc");
    check_exact("empty_pat_list", PatSet{}, {"", "abc", "zzzz"});
    check_exact("no_match", non_null, {"", "a", "ab", "abd", "zzz"});
}

void test_antitests() {
    const size_t lens[] = {0, 1, 2, 7, 8, 9, 15, 16, 17, 31, 32, 33, 63, 64, 65, 127, 128, 129};
    PatSet a_chain;
    for (size_t k : {1, 2, 3, 7, 8, 16, 31, 32, 64}) {
        a_chain.add(std::string(k, 'a'));
        if (k <= 8) a_chain.add(std::string(k, 'a'));
    }
    PatSet struct_pats;
    for (size_t k : {1, 2, 3, 5, 8, 13, 21}) struct_pats.add(fib_word(k));
    for (size_t k : {2, 4, 8, 16, 32}) struct_pats.add(thue_morse(k));
    for (size_t n : lens) {
        check_exact("anti_aaa", a_chain, {std::string(n, 'a')});
        check_exact("anti_tm_fib", struct_pats, {thue_morse(n), fib_word(n)});
    }
}

void test_stress() {
    bench_rng::Xoshiro256ss rng(0x9A0C000900001337ULL);
    for (int tc = 0; tc < 60; ++tc) {
        int alphas[] = {1, 2, 3, 4, 26};
        int alpha = alphas[tc % 5];
        int np = 1 + static_cast<int>(rng.bounded(35));
        PatSet ps;
        std::vector<std::string> chosen;
        for (int i = 0; i < np; ++i) {
            if (!chosen.empty() && rng.bounded(5) == 0) {
                ps.add(chosen[rng.bounded(chosen.size())]);
            } else {
                size_t L = 1 + rng.bounded(12);
                std::string s = rand_str(rng, L, alpha);
                chosen.push_back(s);
                ps.add(s);
            }
        }
        std::vector<std::string> texts;
        for (int t = 0; t < 4; ++t)
            texts.push_back(rand_str(rng, rng.bounded(160), alpha));
        check_exact("stress", ps, texts);
    }
}

void test_lifecycle_aba() {
    PatSet a, b;
    a.add("ab"); a.add("ba"); a.add("a");
    b.add("xyz"); b.add("yz"); b.add("xy"); b.add("z");
    std::string ta = "ababaab", tb = "xyzxyz";
    auto* ca1 = cand::create(a.blob.data(), a.off.data(), a.len.data(), a.len.size());
    auto* cb = cand::create(b.blob.data(), b.off.data(), b.len.data(), b.len.size());
    auto* ca2 = cand::create(a.blob.data(), a.off.data(), a.len.data(), a.len.size());
    int64_t ea = brute(a, ta), eb = brute(b, tb);
    if (cand::count_matches(ca1, ta.data(), ta.size()) != ea ||
        cand::count_matches(cb, tb.data(), tb.size()) != eb ||
        cand::count_matches(ca2, ta.data(), ta.size()) != ea ||
        cand::count_matches(ca1, tb.data(), tb.size()) != brute(a, tb) ||
        cand::count_matches(cb, ta.data(), ta.size()) != brute(b, ta)) {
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
    test_exhaustive_small();
    test_antitests();
    test_stress();
    test_lifecycle_aba();
    std::printf("hidden verify PASS\n");
    return 0;
}
