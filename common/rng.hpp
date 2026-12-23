#pragma once

#include <cstdint>

namespace bench_rng {

struct SplitMix64 {
    uint64_t state;

    explicit SplitMix64(uint64_t seed) : state(seed) {}

    uint64_t next() {
        uint64_t z = (state += 0x9e3779b97f4a7c15ULL);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        return z ^ (z >> 31);
    }
};

struct Xoshiro256ss {
    uint64_t s[4];

    explicit Xoshiro256ss(uint64_t seed) {
        SplitMix64 sm(seed);
        for (int i = 0; i < 4; ++i) s[i] = sm.next();
    }

    static uint64_t rotl(uint64_t x, int k) {
        return (x << k) | (x >> (64 - k));
    }

    uint64_t next_u64() {
        uint64_t result = rotl(s[1] * 5ULL, 7) * 9ULL;
        uint64_t t = s[1] << 17;
        s[2] ^= s[0];
        s[3] ^= s[1];
        s[1] ^= s[2];
        s[0] ^= s[3];
        s[2] ^= t;
        s[3] = rotl(s[3], 45);
        return result;
    }

    // Lemire's nearly divisionless unbiased bounded integer in [0, range).
    uint64_t bounded(uint64_t range) {
        if (range == 0) return 0;
        __uint128_t m = static_cast<__uint128_t>(next_u64()) * range;
        uint64_t l = static_cast<uint64_t>(m);
        if (l < range) {
            uint64_t t = (0ULL - range) % range;
            while (l < t) {
                m = static_cast<__uint128_t>(next_u64()) * range;
                l = static_cast<uint64_t>(m);
            }
        }
        return static_cast<uint64_t>(m >> 64);
    }

    int64_t range_i64(int64_t lo, int64_t hi) {
        uint64_t span = static_cast<uint64_t>(hi) - static_cast<uint64_t>(lo) + 1ULL;
        if (span == 0) return static_cast<int64_t>(next_u64());
        return static_cast<int64_t>(static_cast<uint64_t>(lo) + bounded(span));
    }
};

}  // namespace bench_rng
