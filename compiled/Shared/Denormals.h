#pragma once
#include <cstdint>
#if defined(__x86_64__) || defined(_M_X64)
#include <immintrin.h>
#endif

// For tests: makes this thread round very small numbers to 0, as audio threads often do. Put one in front of every engine test.
struct RoundsToZero {
#if defined(__aarch64__)
    RoundsToZero() { asm volatile("mrs %0, fpcr" : "=r"(before)); asm volatile("msr fpcr, %0" : : "r"(before | (std::uint64_t(1) << 24))); }
    ~RoundsToZero() { asm volatile("msr fpcr, %0" : : "r"(before)); }
    std::uint64_t before = 0;
#elif defined(__x86_64__) || defined(_M_X64)
    RoundsToZero() : before(_mm_getcsr()) { _mm_setcsr(before | 0x8040); }
    ~RoundsToZero() { _mm_setcsr(before); }
    unsigned before;
#endif
    RoundsToZero(const RoundsToZero&) = delete;
};
