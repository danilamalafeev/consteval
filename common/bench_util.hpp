#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <new>
#include <vector>

#ifdef CONST_EVAL_TRACK_MEM
#if defined(__APPLE__)
#include <malloc/malloc.h>
#elif defined(__linux__)
#include <malloc.h>
#endif
#endif

namespace bench_util {

template <class T>
inline void do_not_optimize(T const& val) {
    asm volatile("" : : "r,m"(val) : "memory");
}

inline void clobber_memory() {
    asm volatile("" : : : "memory");
}

inline uint64_t mix64(uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

struct Hash64 {
    uint64_t h = 0x243f6a8885a308d3ULL;

    void add(uint64_t v) { h = mix64(h ^ mix64(v)); }

    void add_i64(int64_t v) { add(static_cast<uint64_t>(v)); }

    void add_i32(int32_t v) { add(static_cast<uint64_t>(static_cast<uint32_t>(v))); }

    void add_bytes(const void* data, size_t n) {
        const auto* p = static_cast<const uint8_t*>(data);
        uint64_t acc = n;
        for (size_t i = 0; i < n; ++i) {
            acc = mix64(acc ^ p[i]);
        }
        add(acc);
    }

    uint64_t value() const { return h; }
};

inline double median_ms(std::vector<double> samples) {
    if (samples.empty()) return 0.0;
    std::sort(samples.begin(), samples.end());
    size_t mid = samples.size() / 2;
    if (samples.size() % 2 == 1) return samples[mid];
    return 0.5 * (samples[mid - 1] + samples[mid]);
}

inline double elapsed_ms(std::chrono::steady_clock::time_point t0,
                         std::chrono::steady_clock::time_point t1) {
    return std::chrono::duration<double, std::milli>(t1 - t0).count();
}

#ifdef CONST_EVAL_TRACK_MEM
inline bool g_mem_tracking = false;
inline int64_t g_mem_current = 0;
inline int64_t g_mem_peak = 0;
inline int64_t g_mem_allocs = 0;

inline size_t usable_size(void* ptr) noexcept {
    if (!ptr) return 0;
#if defined(__APPLE__)
    return malloc_size(ptr);
#elif defined(__linux__)
    return malloc_usable_size(ptr);
#else
    return 0;
#endif
}

inline void mem_reset() noexcept {
    g_mem_current = 0;
    g_mem_peak = 0;
    g_mem_allocs = 0;
}

inline void mem_start() noexcept {
    mem_reset();
    g_mem_tracking = true;
}

inline void mem_stop() noexcept { g_mem_tracking = false; }

struct MemScope {
    MemScope() noexcept { mem_start(); }
    ~MemScope() noexcept { mem_stop(); }
    int64_t peak() const noexcept { return g_mem_peak; }
    int64_t current() const noexcept { return g_mem_current; }
};
#endif

}  // namespace bench_util

#ifdef CONST_EVAL_TRACK_MEM
void* operator new(std::size_t sz) {
    if (sz == 0) sz = 1;
    void* p = std::malloc(sz);
    if (!p) throw std::bad_alloc();
    if (bench_util::g_mem_tracking) {
        size_t u = bench_util::usable_size(p);
        if (u == 0) u = sz;
        bench_util::g_mem_current += static_cast<int64_t>(u);
        if (bench_util::g_mem_current > bench_util::g_mem_peak) {
            bench_util::g_mem_peak = bench_util::g_mem_current;
        }
        bench_util::g_mem_allocs++;
    }
    return p;
}

void* operator new[](std::size_t sz) { return ::operator new(sz); }

void operator delete(void* p) noexcept {
    if (!p) return;
    if (bench_util::g_mem_tracking) {
        size_t u = bench_util::usable_size(p);
        bench_util::g_mem_current -= static_cast<int64_t>(u);
    }
    std::free(p);
}

void operator delete[](void* p) noexcept { ::operator delete(p); }
void operator delete(void* p, std::size_t) noexcept { ::operator delete(p); }
void operator delete[](void* p, std::size_t) noexcept { ::operator delete(p); }

// C++17 over-aligned allocations (e.g., alignas(64) structs / SIMD buffers)
void* operator new(std::size_t sz, std::align_val_t al) {
    if (sz == 0) sz = 1;
    std::size_t alignment = static_cast<std::size_t>(al);
    if (alignment < sizeof(void*)) alignment = sizeof(void*);
    void* p = nullptr;
    if (posix_memalign(&p, alignment, sz) != 0 || !p) throw std::bad_alloc();
    if (bench_util::g_mem_tracking) {
        size_t u = bench_util::usable_size(p);
        if (u == 0) u = sz;
        bench_util::g_mem_current += static_cast<int64_t>(u);
        if (bench_util::g_mem_current > bench_util::g_mem_peak) {
            bench_util::g_mem_peak = bench_util::g_mem_current;
        }
        bench_util::g_mem_allocs++;
    }
    return p;
}

void* operator new[](std::size_t sz, std::align_val_t al) { return ::operator new(sz, al); }
void operator delete(void* p, std::align_val_t) noexcept { ::operator delete(p); }
void operator delete[](void* p, std::align_val_t) noexcept { ::operator delete(p); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept { ::operator delete(p); }
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept { ::operator delete(p); }
#endif
