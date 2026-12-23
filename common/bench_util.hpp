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
#include <dlfcn.h>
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
namespace bench_util::detail {
using malloc_fn = void* (*)(size_t);
using calloc_fn = void* (*)(size_t, size_t);
using realloc_fn = void* (*)(void*, size_t);
using free_fn = void (*)(void*);
using posix_memalign_fn = int (*)(void**, size_t, size_t);
using aligned_alloc_fn = void* (*)(size_t, size_t);

alignas(16) inline unsigned char g_boot_buf[16384];
inline size_t g_boot_off = 0;
inline bool g_in_dlsym = false;

inline bool is_boot_ptr(const void* p) noexcept {
    const auto* cp = static_cast<const unsigned char*>(p);
    return cp >= g_boot_buf && cp < g_boot_buf + sizeof(g_boot_buf);
}

inline void* boot_alloc(size_t n) noexcept {
    size_t aligned = (n + 15) & ~size_t(15);
    if (g_boot_off + aligned > sizeof(g_boot_buf)) return nullptr;
    void* p = g_boot_buf + g_boot_off;
    g_boot_off += aligned;
    return p;
}

template <class Fn>
inline Fn resolve_sym(const char* name) noexcept {
    bool prev = g_in_dlsym;
    g_in_dlsym = true;
    Fn fn = reinterpret_cast<Fn>(dlsym(RTLD_NEXT, name));
    g_in_dlsym = prev;
    return fn;
}

inline malloc_fn real_malloc() noexcept { static malloc_fn f = resolve_sym<malloc_fn>("malloc"); return f; }
inline calloc_fn real_calloc() noexcept { static calloc_fn f = resolve_sym<calloc_fn>("calloc"); return f; }
inline realloc_fn real_realloc() noexcept { static realloc_fn f = resolve_sym<realloc_fn>("realloc"); return f; }
inline free_fn real_free() noexcept { static free_fn f = resolve_sym<free_fn>("free"); return f; }
inline posix_memalign_fn real_posix_memalign() noexcept { static posix_memalign_fn f = resolve_sym<posix_memalign_fn>("posix_memalign"); return f; }
inline aligned_alloc_fn real_aligned_alloc() noexcept { static aligned_alloc_fn f = resolve_sym<aligned_alloc_fn>("aligned_alloc"); return f; }

inline void track_add(void* p, size_t fallback) noexcept {
    if (!bench_util::g_mem_tracking || !p) return;
    size_t u = bench_util::usable_size(p);
    if (u == 0) u = fallback;
    bench_util::g_mem_current += static_cast<int64_t>(u);
    if (bench_util::g_mem_current > bench_util::g_mem_peak) {
        bench_util::g_mem_peak = bench_util::g_mem_current;
    }
    bench_util::g_mem_allocs++;
}

inline void track_sub(void* p) noexcept {
    if (!bench_util::g_mem_tracking || !p || is_boot_ptr(p)) return;
    bench_util::g_mem_current -= static_cast<int64_t>(bench_util::usable_size(p));
}
}  // namespace bench_util::detail

extern "C" {
void* malloc(std::size_t sz) {
    if (bench_util::detail::g_in_dlsym) return bench_util::detail::boot_alloc(sz ? sz : 1);
    auto fn = bench_util::detail::real_malloc();
    if (!fn) return nullptr;
    void* p = fn(sz ? sz : 1);
    bench_util::detail::track_add(p, sz ? sz : 1);
    return p;
}

void* calloc(std::size_t n, std::size_t sz) {
    if (bench_util::detail::g_in_dlsym) return bench_util::detail::boot_alloc(n * sz);
    auto fn = bench_util::detail::real_calloc();
    if (!fn) return nullptr;
    void* p = fn(n, sz);
    bench_util::detail::track_add(p, n * sz);
    return p;
}

void* realloc(void* ptr, std::size_t sz) {
    if (bench_util::detail::is_boot_ptr(ptr)) return nullptr;
    size_t old_u = (bench_util::g_mem_tracking && ptr) ? bench_util::usable_size(ptr) : 0;
    auto fn = bench_util::detail::real_realloc();
    if (!fn) return nullptr;
    void* p = fn(ptr, sz);
    if (bench_util::g_mem_tracking) {
        if (p) {
            bench_util::g_mem_current -= static_cast<int64_t>(old_u);
            bench_util::detail::track_add(p, sz);
        } else if (sz == 0 && ptr) {
            bench_util::g_mem_current -= static_cast<int64_t>(old_u);
        }
    }
    return p;
}

void free(void* ptr) {
    if (!ptr || bench_util::detail::is_boot_ptr(ptr)) return;
    bench_util::detail::track_sub(ptr);
    if (auto fn = bench_util::detail::real_free()) fn(ptr);
}

int posix_memalign(void** memptr, std::size_t alignment, std::size_t size) {
    auto fn = bench_util::detail::real_posix_memalign();
    if (!fn) return 12;
    int rc = fn(memptr, alignment, size);
    if (rc == 0 && memptr) bench_util::detail::track_add(*memptr, size);
    return rc;
}

void* aligned_alloc(std::size_t alignment, std::size_t size) {
    auto fn = bench_util::detail::real_aligned_alloc();
    if (!fn) return nullptr;
    void* p = fn(alignment, size);
    bench_util::detail::track_add(p, size);
    return p;
}
}

void* operator new(std::size_t sz) {
    auto fn = bench_util::detail::real_malloc();
    void* p = fn ? fn(sz ? sz : 1) : nullptr;
    if (!p) throw std::bad_alloc();
    bench_util::detail::track_add(p, sz ? sz : 1);
    return p;
}

void* operator new[](std::size_t sz) { return ::operator new(sz); }

void operator delete(void* p) noexcept {
    if (!p || bench_util::detail::is_boot_ptr(p)) return;
    bench_util::detail::track_sub(p);
    if (auto fn = bench_util::detail::real_free()) fn(p);
}

void operator delete[](void* p) noexcept { ::operator delete(p); }
void operator delete(void* p, std::size_t) noexcept { ::operator delete(p); }
void operator delete[](void* p, std::size_t) noexcept { ::operator delete(p); }

void* operator new(std::size_t sz, std::align_val_t al) {
    std::size_t alignment = static_cast<std::size_t>(al);
    if (alignment < sizeof(void*)) alignment = sizeof(void*);
    void* p = nullptr;
    auto fn = bench_util::detail::real_posix_memalign();
    if (!fn || fn(&p, alignment, sz ? sz : 1) != 0 || !p) throw std::bad_alloc();
    bench_util::detail::track_add(p, sz ? sz : 1);
    return p;
}

void* operator new[](std::size_t sz, std::align_val_t al) { return ::operator new(sz, al); }
void operator delete(void* p, std::align_val_t) noexcept { ::operator delete(p); }
void operator delete[](void* p, std::align_val_t) noexcept { ::operator delete(p); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept { ::operator delete(p); }
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept { ::operator delete(p); }
#endif
