#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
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

struct PatSet {
    std::vector<char> blob;
    std::vector<uint32_t> off;
    std::vector<uint32_t> len;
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

void check_case(const char* name, const PatSet& ps,
                const std::vector<std::string>& texts) {
    const char* blob = ps.blob.empty() ? nullptr : ps.blob.data();
    const uint32_t* off = ps.off.empty() ? nullptr : ps.off.data();
    const uint32_t* len = ps.len.empty() ? nullptr : ps.len.data();

    ref::Context* rc = ref::create(blob, off, len, ps.len.size());
    cand::Context* cc = cand::create(blob, off, len, ps.len.size());
    for (const auto& t : texts) {
        const char* tp = t.empty() ? nullptr : t.data();
        int64_t exp = brute(ps, t);
        int64_t rv = ref::count_matches(rc, tp, t.size());
        int64_t cv = cand::count_matches(cc, tp, t.size());
        if (rv != exp || cv != exp) {
            std::fprintf(stderr, "FAIL [%s]: exp=%lld ref=%lld cand=%lld\n",
                         name, (long long)exp, (long long)rv, (long long)cv);
            std::abort();
        }
    }
    ref::destroy(rc);
    cand::destroy(cc);
}

}  // namespace

int main() {
    {
        PatSet empty;
        check_case("empty_pats", empty, {"", "a", "abcde"});
    }
    {
        PatSet ps;
        ps.add("a");
        ps.add("aa");
        ps.add("aaa");
        ps.add("aa");
        ps.add("b");
        ps.add("ab");
        ps.add("ba");
        check_case("dups_overlap", ps, {"", "a", "aaaa", "ababa", "zzzz"});
    }
    {
        PatSet ps;
        ps.add("");
        ps.add("a");
        check_case("with_empty_pat", ps, {"", "a", "ba", "aaa"});
    }
    SplitMix64 rng(0x12345678ULL);
    for (int tc = 0; tc < 30; ++tc) {
        int alpha = (tc % 3 == 0) ? 2 : (tc % 3 == 1 ? 4 : 26);
        int np = 1 + static_cast<int>(rng.bounded(25));
        PatSet ps;
        for (int i = 0; i < np; ++i) {
            int L = 1 + static_cast<int>(rng.bounded(8));
            std::string s(L, 'a');
            for (char& ch : s) ch = static_cast<char>('a' + rng.bounded(alpha));
            ps.add(s);
        }
        std::vector<std::string> texts;
        for (int t = 0; t < 4; ++t) {
            int tl = static_cast<int>(rng.bounded(80));
            std::string s(tl, 'a');
            for (char& ch : s) ch = static_cast<char>('a' + rng.bounded(alpha));
            texts.push_back(std::move(s));
        }
        check_case("random", ps, texts);
    }
    cand::destroy(nullptr);
    ref::destroy(nullptr);
    std::printf("dev_verify PASS\n");
    return 0;
}
