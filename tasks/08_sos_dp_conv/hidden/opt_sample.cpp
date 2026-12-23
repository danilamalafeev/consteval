#include "interface.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace TASK_NS {

namespace {

template <bool IsSuperset, bool IsInv>
inline void sos_bit_pass(int64_t* __restrict__ dp, size_t n, uint32_t bit) {
    const size_t step = size_t{1} << bit;
    const size_t step2 = step << 1;
    for (size_t base = 0; base < n; base += step2) {
        int64_t* __restrict__ lo = dp + base;
        int64_t* __restrict__ hi = lo + step;
        if constexpr (!IsSuperset && !IsInv) {
            for (size_t i = 0; i < step; ++i) hi[i] += lo[i];
        } else if constexpr (!IsSuperset && IsInv) {
            for (size_t i = 0; i < step; ++i) hi[i] -= lo[i];
        } else if constexpr (IsSuperset && !IsInv) {
            for (size_t i = 0; i < step; ++i) lo[i] += hi[i];
        } else {
            for (size_t i = 0; i < step; ++i) lo[i] -= hi[i];
        }
    }
}

template <bool IsSuperset, bool IsInv>
inline void sos_low3_fused(int64_t* __restrict__ dp, size_t n) {
    for (size_t base = 0; base < n; base += 8) {
        int64_t x0 = dp[base + 0], x1 = dp[base + 1], x2 = dp[base + 2], x3 = dp[base + 3];
        int64_t x4 = dp[base + 4], x5 = dp[base + 5], x6 = dp[base + 6], x7 = dp[base + 7];
        if constexpr (!IsSuperset && !IsInv) {
            x1 += x0; x3 += x2; x5 += x4; x7 += x6;
            x2 += x0; x3 += x1; x6 += x4; x7 += x5;
            x4 += x0; x5 += x1; x6 += x2; x7 += x3;
        } else if constexpr (!IsSuperset && IsInv) {
            x1 -= x0; x3 -= x2; x5 -= x4; x7 -= x6;
            x2 -= x0; x3 -= x1; x6 -= x4; x7 -= x5;
            x4 -= x0; x5 -= x1; x6 -= x2; x7 -= x3;
        } else if constexpr (IsSuperset && !IsInv) {
            x0 += x1; x2 += x3; x4 += x5; x6 += x7;
            x0 += x2; x1 += x3; x4 += x6; x5 += x7;
            x0 += x4; x1 += x5; x2 += x6; x3 += x7;
        } else {
            x0 -= x1; x2 -= x3; x4 -= x5; x6 -= x7;
            x0 -= x2; x1 -= x3; x4 -= x6; x5 -= x7;
            x0 -= x4; x1 -= x5; x2 -= x6; x3 -= x7;
        }
        dp[base + 0] = x0; dp[base + 1] = x1; dp[base + 2] = x2; dp[base + 3] = x3;
        dp[base + 4] = x4; dp[base + 5] = x5; dp[base + 6] = x6; dp[base + 7] = x7;
    }
}

template <bool IsSuperset, bool IsInv>
void sos_transform(int64_t* __restrict__ dp, uint32_t bits) {
    const size_t n = size_t{1} << bits;
    if (bits < 3) {
        for (uint32_t b = 0; b < bits; ++b) sos_bit_pass<IsSuperset, IsInv>(dp, n, b);
        return;
    }
    constexpr uint32_t TILE_BITS = 11;  // 2048 * 8B = 16 KB L1-resident tile
    const uint32_t tile_b = std::min(bits, TILE_BITS);
    const size_t tile_n = size_t{1} << tile_b;
    for (size_t base = 0; base < n; base += tile_n) {
        int64_t* __restrict__ sub = dp + base;
        sos_low3_fused<IsSuperset, IsInv>(sub, tile_n);
        for (uint32_t b = 3; b < tile_b; ++b) {
            sos_bit_pass<IsSuperset, IsInv>(sub, tile_n, b);
        }
    }
    for (uint32_t b = tile_b; b < bits; ++b) {
        sos_bit_pass<IsSuperset, IsInv>(dp, n, b);
    }
}

}  // namespace

void solve_sos_or_and_conv(uint32_t bits, const int64_t* a, const int64_t* b,
                           int64_t* out_or, int64_t* out_and) {
    const size_t n = size_t{1} << bits;
    const size_t bytes = n * sizeof(int64_t);
    std::vector<int64_t> tmp(n);
    int64_t* __restrict__ tbuf = tmp.data();

    // OR convolution (copy into out_or and tmp, transform, multiply, invert)
    std::memcpy(out_or, a, bytes);
    std::memcpy(tbuf, b, bytes);
    sos_transform<false, false>(out_or, bits);
    sos_transform<false, false>(tbuf, bits);
    for (size_t i = 0; i < n; ++i) out_or[i] *= tbuf[i];
    sos_transform<false, true>(out_or, bits);

    // AND convolution
    std::memcpy(out_and, a, bytes);
    std::memcpy(tbuf, b, bytes);
    sos_transform<true, false>(out_and, bits);
    sos_transform<true, false>(tbuf, bits);
    for (size_t i = 0; i < n; ++i) out_and[i] *= tbuf[i];
    sos_transform<true, true>(out_and, bits);
}

}  // namespace TASK_NS
