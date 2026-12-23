#include "interface.hpp"

#include <bitset>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace TASK_NS {

namespace {

template <size_t MAXM>
int gauss_f2(std::vector<std::bitset<MAXM>> a, std::vector<int> b, int m,
             std::bitset<MAXM>& ans) {
    int n = static_cast<int>(a.size()), rank = 0;
    for (int& x : b) x &= 1;
    std::vector<int> where(static_cast<size_t>(m), -1);
    for (int col = 0, row = 0; col < m && row < n; col++) {
        int sel = -1;
        for (int i = row; i < n; i++) {
            if (a[static_cast<size_t>(i)][static_cast<size_t>(col)]) {
                sel = i;
                break;
            }
        }
        if (sel == -1) continue;
        std::swap(a[static_cast<size_t>(sel)], a[static_cast<size_t>(row)]);
        std::swap(b[static_cast<size_t>(sel)], b[static_cast<size_t>(row)]);
        where[static_cast<size_t>(col)] = row;
        for (int i = 0; i < n; i++) {
            if (i != row && a[static_cast<size_t>(i)][static_cast<size_t>(col)]) {
                a[static_cast<size_t>(i)] ^= a[static_cast<size_t>(row)];
                b[static_cast<size_t>(i)] ^= b[static_cast<size_t>(row)];
            }
        }
        row++;
        rank++;
    }
    for (int i = rank; i < n; i++) {
        if (b[static_cast<size_t>(i)]) return -1;
    }
    ans.reset();
    for (int j = 0; j < m; j++) {
        if (where[static_cast<size_t>(j)] != -1 &&
            b[static_cast<size_t>(where[static_cast<size_t>(j)])]) {
            ans.set(static_cast<size_t>(j));
        }
    }
    return rank;
}

}  // namespace

int32_t solve_gauss_f2(size_t n, size_t m, const uint64_t* a_bits, size_t row_words,
                       const uint8_t* b, uint64_t* out_x_bits) {
    if (n == 0) {
        for (size_t w = 0; w < row_words; ++w) {
            out_x_bits[w] = 0;
        }
        return 0;
    }
    if (m == 0) {
        for (size_t i = 0; i < n; ++i) {
            if (b[i] & 1u) return -1;
        }
        return 0;
    }

    constexpr size_t MAXM = 2048;
    std::vector<std::bitset<MAXM>> a(n);
    std::vector<int> bv(n);
    for (size_t i = 0; i < n; ++i) {
        bv[i] = static_cast<int>(b[i] & 1u);
        const uint64_t* row_ptr = a_bits + i * row_words;
        for (size_t j = 0; j < m; ++j) {
            if ((row_ptr[j >> 6] >> (j & 63)) & 1ULL) {
                a[i].set(j);
            }
        }
    }

    std::bitset<MAXM> ans;
    int rank = gauss_f2<MAXM>(std::move(a), std::move(bv), static_cast<int>(m), ans);
    if (rank < 0) return -1;

    for (size_t w = 0; w < row_words; ++w) {
        out_x_bits[w] = 0;
    }
    for (size_t j = 0; j < m; ++j) {
        if (ans.test(j)) {
            out_x_bits[j >> 6] |= (1ULL << (j & 63));
        }
    }
    return static_cast<int32_t>(rank);
}

}  // namespace TASK_NS
