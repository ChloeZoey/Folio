// Host-side unit tests for the Calculator's modes (tip, discount, percent,
// loan, units, dates, field entry). Run: tools/test.sh
#include "apps/CalcModes.hpp"
#include <cmath>
#include <cstdio>
#include <string>

int fails = 0;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
#define STR(a, b) do { const std::string got_ = (a); if (got_ != (b)) { fails++; printf("FAIL line %d: %s = \"%s\", want \"%s\"\n", __LINE__, #a, got_.c_str(), b); } } while (0)
static bool near(double a, double b, double eps = 1e-9) { return std::fabs(a - b) <= eps * (1 + std::fabs(b)); }

static std::string typed(const char* keys, calcm::Kind kind)
{
    std::string s;
    for (const char* k = keys; *k; k++) {
        if (*k == '<') calcm::backspace(s);
        else if (*k == '~') calcm::toggleSign(s, kind);
        else calcm::typeChar(s, *k, kind);
    }
    return s;
}

int main() {
    using namespace calcm;
    using K = Kind;

    // Field entry
    STR(typed("48.505", K::Money), "48.50");     // money stops at 2 decimals
    STR(typed("007", K::Money), "7");            // leading zeros replaced
    STR(typed(".5", K::Money), "0.5");
    STR(typed("1..2", K::Number), "1.2");        // second point ignored
    STR(typed("12.3456789", K::Number), "12.345678");
    STR(typed("18.125", K::Percent), "18.125");
    STR(typed("18.1259", K::Percent), "18.125");
    STR(typed("0123", K::Count), "123");         // no 0 people
    STR(typed("1234", K::Count), "123");
    STR(typed("2.5", K::Count), "25");
    STR(typed("5~", K::Number), "-5");
    STR(typed("5~~", K::Number), "5");
    STR(typed("5~", K::Money), "5");             // money has no sign
    STR(typed("5~<", K::Number), "");            // "-" alone clears
    STR(typed("1234567890123", K::Number), "123456789012");

    CHECK(parseCents("48.5") == 4850);
    CHECK(parseCents("48.505") == 4851);
    CHECK(parseCents("0.994") == 99);
    CHECK(parseCents("12") == 1200);
    CHECK(parseCents("") == 0);
    CHECK(parseCents(".07") == 7);
    CHECK(parseCents("-3.5") == -350);
    CHECK(near(parse("12.5"), 12.5));
    CHECK(near(parse("", 7), 7));
    CHECK(near(parse("-", 7), 7));
    CHECK(near(parse("3."), 3));

    // Formatting
    STR(money(0), "$0.00");
    STR(money(5), "$0.05");
    STR(money(123456), "$1,234.56");
    STR(money(-300), "-$3.00");
    STR(money(100000000), "$1,000,000.00");
    STR(number(1234.5, 2), "1,234.5");
    STR(number(-0.001, 2), "0");
    STR(number(1e6, 0), "1,000,000");
    STR(number(2.0 / 3, 2), "0.67");
    STR(sig(12 / 1.609344), "7.45645");
    STR(sig(1609.344), "1,609.34");
    STR(sig(0.000123456789), "0.000123457");
    STR(sig(0), "0");
    STR(sig(2.5e15), "2.5e15");
    STR(sig(-40), "-40");
    STR(sig(999999.7), "1,000,000");
    STR(percent(18.75), "18.75%");
    STR(signedPercent(433.333333), "+433.33%");
    STR(signedPercent(-20), "-20%");
    STR(signedPercent(0), "0%");

    // Tip
    Tip t = tip(4850, 18, 2, false);
    CHECK(t.tip == 873 && t.total == 5723 && t.each == 2862);   // share rounded up to cover the bill
    t = tip(4850, 18, 2, true);
    CHECK(t.each == 2900 && t.total == 5800 && t.tip == 950);
    CHECK(near(t.effectivePct, 950 * 100.0 / 4850));
    t = tip(4850, 15, 1, false);
    CHECK(t.tip == 728 && t.total == 5578 && t.each == 5578);   // 727.5 rounds half up
    t = tip(10000, 20, 3, false);
    CHECK(t.tip == 2000 && t.total == 12000 && t.each == 4000);
    t = tip(1000, 0, 3, false);
    CHECK(t.each == 334);
    t = tip(2000, 20, 0, false);                                // 0 people counts as 1
    CHECK(t.each == 2400);
    t = tip(2400, 0, 1, true);                                  // already whole: no change
    CHECK(t.each == 2400 && t.tip == 0);

    // Discount
    Discount d = discount(5999, 25, 8.25);
    CHECK(d.savings == 1500 && d.afterDiscount == 4499 && d.tax == 371 && d.finalPrice == 4870);
    d = discount(1000, 150, 0);                                  // clamped to 100%
    CHECK(d.savings == 1000 && d.finalPrice == 0);
    d = discount(1000, 0, 10);
    CHECK(d.savings == 0 && d.tax == 100 && d.finalPrice == 1100);

    // Percent
    double out = 0;
    CHECK(near(percentOf(15, 80), 12));
    CHECK(whatPercent(15, 80, out) && near(out, 18.75));
    CHECK(!whatPercent(15, 0, out));
    CHECK(percentChange(80, 100, out) && near(out, 25));
    CHECK(percentChange(100, 80, out) && near(out, -20));
    CHECK(percentChange(-50, -25, out) && near(out, 50));
    CHECK(!percentChange(0, 5, out));

    // Loan
    Loan l = loan(20000000, 6, 30);
    CHECK(l.ok && l.months == 360 && l.payment == 119910);
    CHECK(l.total == 119910LL * 360 && l.interest == 119910LL * 360 - 20000000);
    l = loan(1000000, 5, 5);
    CHECK(l.ok && l.months == 60 && l.payment == 18871);
    l = loan(100000, 0, 0.25);                                  // 0%: 3 payments covering it
    CHECK(l.ok && l.months == 3 && l.payment == 33334 && l.interest == 0);
    CHECK(!loan(0, 5, 5).ok);
    CHECK(!loan(100000, 5, 0).ok);

    // Units
    CHECK(near(convert(0, 3, 7, 1), 1000 / 1609.344));           // km -> mi
    CHECK(near(convert(0, 7, 3, 1), 1.609344));                  // mi -> km
    CHECK(near(convert(0, 5, 4, 1), 12));                        // ft -> in
    CHECK(near(convert(1, 5, 4, 1), 16));                        // lb -> oz
    CHECK(near(convert(1, 6, 5, 1), 14));                        // st -> lb
    CHECK(near(convert(2, 8, 7, 1), 4));                         // gal -> qt
    CHECK(near(convert(2, 5, 3, 1), 16));                        // cup -> tbsp
    CHECK(near(convert(2, 3, 2, 1), 3));                         // tbsp -> tsp
    CHECK(near(convert(kTemperature, 0, 1, 100), 212));
    CHECK(near(convert(kTemperature, 1, 0, -40), -40));
    CHECK(near(convert(kTemperature, 2, 0, 0), -273.15));
    CHECK(near(convert(kTemperature, 1, 2, 32), 273.15));
    CHECK(near(convert(4, 1, 0, 36), 10));                       // km/h -> m/s
    CHECK(near(convert(4, 2, 1, 1), 1.609344));                  // mph -> km/h
    CHECK(near(convert(5, 7, 1, 1), 4046.8564224));              // acre -> m2
    CHECK(near(convert(5, 8, 7, 1), 640));                       // mi2 -> acres
    CHECK(near(convert(5, 1, 5, 1), 1 / 0.09290304));
    for (int c = 0; c < categoryCount(); c++) {
        const Category& cat = category(c);
        CHECK(cat.defFrom < cat.count && cat.defTo < cat.count);
        for (int a = 0; a < cat.count; a++)
            for (int b = 0; b < cat.count; b++)
                CHECK(near(convert(c, b, a, convert(c, a, b, 3.7)), 3.7, 1e-9));   // round trip
    }

    // Dates
    STR(weeksDays(0), "0 days");
    STR(weeksDays(1), "1 day");
    STR(weeksDays(7), "1 week");
    STR(weeksDays(23), "3 weeks 2 days");
    STR(weeksDays(-15), "2 weeks 1 day");
    STR(calendarSpanText(20261216, 20261216), "0 days");
    STR(calendarSpanText(20261216, 20280219), "1 year 2 months 3 days");
    STR(calendarSpanText(20280219, 20261216), "1 year 2 months 3 days");
    STR(calendarSpanText(20260101, 20260201), "1 month");

    printf(fails ? "calcmodes: %d FAILED\n" : "calcmodes: all passed\n", fails);
    return fails != 0;
}
