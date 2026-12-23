#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#define TASK_NS ref
#include "interface.hpp"
#undef TASK_NS

#define TASK_NS cand
#include "interface.hpp"
#undef TASK_NS

namespace {

uint64_t rng_state = 0xabcdef0123456789ULL;
uint64_t next_u64() {
    uint64_t z = (rng_state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

void check(const char* name, const std::vector<int64_t>& a, const std::vector<int64_t>& b) {
    size_t out_sz = (a.empty() || b.empty()) ? 0 : (a.size() + b.size() - 1);
    std::vector<int64_t> rout(out_sz, -1), cout(out_sz, -2);
    ref::ntt_convolve(a.empty() ? nullptr : a.data(), a.size(),
                      b.empty() ? nullptr : b.data(), b.size(),
                      out_sz ? rout.data() : nullptr);
    cand::ntt_convolve(a.empty() ? nullptr : a.data(), a.size(),
                       b.empty() ? nullptr : b.data(), b.size(),
                       out_sz ? cout.data() : nullptr);
    for (size_t i = 0; i < out_sz; ++i) {
        if (cout[i] != rout[i] || cout[i] < 0 || cout[i] >= 998244353LL) {
            std::fprintf(stderr, "FAIL %s i=%zu ref=%lld cand=%lld\n",
                         name, i, static_cast<long long>(rout[i]), static_cast<long long>(cout[i]));
            std::exit(1);
        }
    }
}

}  // namespace

int main() {
    check("empty_l", {}, {1, 2, 3});
    check("empty_r", {1, 2}, {});
    check("single", {-998244354LL}, {1996488707LL});
    const size_t lens[] = {1, 2, 7, 8, 9, 16, 17, 64, 65, 255, 257};
    for (size_t n : lens) {
        std::vector<int64_t> a(n), b(n / 2 + 1);
        for (auto& x : a) x = static_cast<int64_t>(next_u64() % 2000000000000ULL) - 1000000000000LL;
        for (auto& x : b) x = static_cast<int64_t>(next_u64() % 2000000000000ULL) - 1000000000000LL;
        check("dev", a, b);
    }
    std::printf("dev_verify OK\n");
    return 0;
}
