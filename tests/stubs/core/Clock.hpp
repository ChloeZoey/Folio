#pragma once
// Host test stub for core/Clock.hpp (the real one needs libctru).
#include <cstddef>
#include <cstdint>
#include <cstdio>
typedef int64_t s64;
struct LocalTime { int year, month, day, weekday, hour, minute, second, millis; };
namespace rtc {
inline uint64_t nowMs() { return 0; }   // core/AppVault.cpp (benchmarks)
inline LocalTime now() { return LocalTime{2026, 11, 16, 3, 12, 0, 0, 0}; }
inline const char* monthName(int m) {
    static const char* const k[] = {"January","February","March","April","May","June","July","August","September","October","November","December"};
    return k[m];
}
inline void formatHM(char* out, size_t n, int hour, int minute, bool) { snprintf(out, n, "%02d:%02d", hour, minute); }
}
