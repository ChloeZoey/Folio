// Host-side tests for first-run defaults from the console's settings
// (core/ConsoleDefaults) and the day-first date order (core/Date). Run: tools/test.sh
#include <cstdio>
#include <string>

#include "core/ConsoleDefaults.hpp"
#include "core/Date.hpp"

using namespace consoledefaults;
int fails = 0;

void expect(const char* what, const Defaults& d, bool use24h, bool dayFirst, const char* currency)
{
    if (d.use24h != use24h || d.dayFirst != dayFirst || d.currency != currency) {
        fails++;
        printf("FAIL %-34s got %s %s %s, want %s %s %s\n", what, d.use24h ? "24h" : "12h", d.dayFirst ? "d/m" : "m/d",
               d.currency.c_str(), use24h ? "24h" : "12h", dayFirst ? "d/m" : "m/d", currency);
    }
}

void same(const char* what, const std::string& got, const char* want)
{
    if (got != want) { fails++; printf("FAIL %-34s got \"%s\" want \"%s\"\n", what, got.c_str(), want); }
}

Console con(int language, int region, int country) { Console c; c.language = language; c.region = region; c.country = country; return c; }

int main()
{
    // The country decides.
    expect("US console", pick(con(1, 1, 49)), false, false, "$");
    expect("US console, Spanish", pick(con(5, 1, 49)), false, false, "$");
    expect("Canada", pick(con(2, 1, 18)), false, false, "$");
    expect("Mexico", pick(con(5, 1, 36)), false, true, "$");
    expect("Brazil", pick(con(9, 1, 16)), true, true, "R$");
    expect("UK", pick(con(1, 2, 110)), true, true, "\u00A3");
    expect("Germany", pick(con(3, 2, 78)), true, true, "\u20AC");
    expect("France", pick(con(2, 2, 77)), true, true, "\u20AC");
    expect("Sweden", pick(con(1, 2, 107)), true, true, "kr");
    expect("Switzerland", pick(con(3, 2, 108)), true, true, "CHF");
    expect("Australia", pick(con(1, 3, 65)), false, true, "$");
    expect("New Zealand", pick(con(1, 3, 95)), false, true, "$");
    expect("Japan", pick(con(0, 0, 1)), true, false, "\u00A5");
    expect("Japan, English menus", pick(con(1, 0, 1)), true, false, "\u00A5");
    expect("Taiwan", pick(con(11, 6, 128)), false, false, "NT$");
    // An unknown country: the region (and language).
    expect("Americas, unknown country", pick(con(1, 1, 99 + 150)), false, false, "$");
    expect("Europe, English", pick(con(1, 2, 0)), true, true, "\u00A3");
    expect("Europe, German", pick(con(3, 2, 0)), true, true, "\u20AC");
    expect("Europe, Russian", pick(con(10, 2, 0)), true, true, "$");
    expect("Australia region", pick(con(1, 3, 0)), false, true, "$");
    expect("Japan region", pick(con(0, 0, 0)), true, false, "\u00A5");
    expect("China region", pick(con(6, 4, 0)), true, false, "\u00A5");
    // Nothing could be read: Folio as it always was.
    expect("nothing read", pick(Console()), false, false, "$");
    expect("only French", pick(con(2, -1, 0)), true, true, "\u20AC");
    expect("only English", pick(con(1, -1, 0)), false, false, "$");
    same("country name", countryName(49), "United States");
    same("unknown country name", countryName(250), "");

    // Date order.
    const int d = date::pack(2026, 12, 16);
    date::setDayFirst(false);
    same("month first short", date::formatShort(d), "Wed, Dec 16");
    same("month first long", date::formatLong(d), "December 16, 2026");
    same("month first monthDayYear", date::monthDayYear(2026, 12, 16), "Dec 16, 2026");
    date::setDayFirst(true);
    same("day first short", date::formatShort(d), "Wed 16 Dec");
    same("day first long", date::formatLong(d), "16 December 2026");
    same("day first monthDay", date::monthDay(1, 5), "5 Jan");
    same("day first monthDayYear", date::monthDayYear(2026, 12, 16), "16 Dec 2026");
    date::setDayFirst(false);

    if (fails) { printf("consoledefaults: %d failed\n", fails); return 1; }
    printf("consoledefaults: all tests passed\n");
    return 0;
}
