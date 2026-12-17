#pragma once
// Host test stub for core/Clock.hpp (the real one needs libctru).
#include <cstdint>
typedef int64_t s64;
struct LocalTime { int year, month, day, weekday, hour, minute, second, millis; };
namespace rtc {
inline LocalTime now() { return LocalTime{2026, 11, 16, 3, 12, 0, 0, 0}; }
inline const char* monthName(int m) {
    static const char* const k[] = {"January","February","March","April","May","June","July","August","September","October","November","December"};
    return k[m];
}
}
