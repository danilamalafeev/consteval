#include "interface.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace TASK_NS {

namespace {

void sos_subsets(std::vector<int64_t>& dp) {
    int n = static_cast<int>(dp.size());
    for (int bit = 0; (1 << bit) < n; ++bit) {
        for (int mask = 0; mask < n; ++mask) {
            if (mask & (1 << bit)) {
                dp[mask] += dp[mask ^ (1 << bit)];
            }
        }
    }
}

void inv_sos_subsets(std::vector<int64_t>& dp) {
    int n = static_cast<int>(dp.size());
    for (int bit = 0; (1 << bit) < n; ++bit) {
        for (int mask = 0; mask < n; ++mask) {
            if (mask & (1 << bit)) {
                dp[mask] -= dp[mask ^ (1 << bit)];
            }
        }
    }
}

void sos_supersets(std::vector<int64_t>& dp) {
    int n = static_cast<int>(dp.size());
    for (int bit = 0; (1 << bit) < n; ++bit) {
        for (int mask = 0; mask < n; ++mask) {
            if (!(mask & (1 << bit))) {
                dp[mask] += dp[mask ^ (1 << bit)];
            }
        }
    }
}

void inv_sos_supersets(std::vector<int64_t>& dp) {
    int n = static_cast<int>(dp.size());
    for (int bit = 0; (1 << bit) < n; ++bit) {
        for (int mask = 0; mask < n; ++mask) {
            if (!(mask & (1 << bit))) {
                dp[mask] -= dp[mask ^ (1 << bit)];
            }
        }
    }
}

}  // namespace

void solve_sos_or_and_conv(uint32_t bits, const int64_t* a, const int64_t* b,
                           int64_t* out_or, int64_t* out_and) {
    size_t n = size_t{1} << bits;

    // OR convolution via subset zeta/Mobius transforms
    {
        std::vector<int64_t> fa(a, a + n);
        std::vector<int64_t> fb(b, b + n);
        sos_subsets(fa);
        sos_subsets(fb);
        for (size_t i = 0; i < n; ++i) fa[i] *= fb[i];
        inv_sos_subsets(fa);
        for (size_t i = 0; i < n; ++i) out_or[i] = fa[i];
    }

    // AND convolution via superset zeta/Mobius transforms
    {
        std::vector<int64_t> fa(a, a + n);
        std::vector<int64_t> fb(b, b + n);
        sos_supersets(fa);
        sos_supersets(fb);
        for (size_t i = 0; i < n; ++i) fa[i] *= fb[i];
        inv_sos_supersets(fa);
        for (size_t i = 0; i < n; ++i) out_and[i] = fa[i];
    }
}

}  // namespace TASK_NS
