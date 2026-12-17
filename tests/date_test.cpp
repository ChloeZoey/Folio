// Host-side unit tests for date math. Run: tools/test.sh
// Clock.hpp is stubbed so this compiles without libctru.
#include "core/Date.hpp"
#include <cstdio>
int fails = 0;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
int main() {
    using namespace date;
    CHECK(weekday(2026, 12, 16) == 3);          // Wednesday
    CHECK(weekday(2000, 1, 1) == 6);            // Saturday
    CHECK(weekday(1970, 1, 1) == 4);
    CHECK(daysInMonth(2024, 2) == 29 && daysInMonth(2026, 2) == 28 && daysInMonth(2100, 2) == 28 && daysInMonth(2000, 2) == 29);
    CHECK(addDays(20261231, 1) == 20270101);
    CHECK(addDays(20240228, 1) == 20240229);
    CHECK(addDays(20260301, -1) == 20260228);
    CHECK(addMonths(20260131, 1) == 20260228);
    CHECK(addMonths(20261215, 1) == 20270115);
    CHECK(addMonths(20260115, -1) == 20251215);
    CHECK(diffDays(20261216, 20270101) == 16);
    for (long z = -1000; z < 40000; z += 37) {
        Ymd a = unpack(fromDays(z));
        CHECK(daysFromCivil(a.y, a.m, a.d) == z);
    }
    printf(fails ? "date: %d FAILED\n" : "date: all passed\n", fails);
    return fails != 0;
}
