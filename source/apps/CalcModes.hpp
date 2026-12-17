#pragma once
// Pure math for the Calculator's extra modes: tip, discount, percent, loan,
// unit conversion and date spans, plus the number entry and formatting rules
// for their fields. No 3DS APIs; unit-tested on the PC (tests/calcmodes_test.cpp).
//
// Money is kept in whole cents (long long) so totals always add up; amounts
// are rounded half away from zero, and a per-person share is rounded up to
// the cent so the shares always cover the bill.

#include <string>

namespace calcm {

// ------------------------------------------------------------ fields
// What a field holds decides what can be typed into it.
enum class Kind {
    Money,     // up to 2 decimals
    Percent,   // up to 3 decimals
    Count,     // whole number 1-999 (people)
    Number,    // up to 6 decimals, may be negative
};

// Types a digit or '.' into `text`. Returns false (text unchanged) when it
// can't go there: a second point, too many decimals, too long, a point in a
// count. A lone leading 0 is replaced by the next digit.
bool typeChar(std::string& text, char c, Kind kind);
void backspace(std::string& text);
// Adds or removes a leading '-' (Number fields only; false otherwise).
bool toggleSign(std::string& text, Kind kind);

double parse(const std::string& text, double def = 0);   // "" or "-" -> def
long long parseCents(const std::string& text);           // "48.5" -> 4850

// ------------------------------------------------------------ formatting
std::string money(long long cents);                 // "$1,234.56", "-$3.00"
std::string number(double v, int maxDecimals);      // "1,234.5" (trailing zeros dropped)
std::string sig(double v, int digits = 6);          // 6 significant digits, grouped; "1.5e15" when huge or tiny
std::string percent(double v, int maxDecimals = 2); // "18.75%"
std::string signedPercent(double v);                // "+433.33%", "-20%"

// ------------------------------------------------------------ tip
struct Tip {
    long long tip = 0, total = 0, each = 0;   // cents
    double effectivePct = 0;                  // after rounding up
};
// `people` < 1 counts as 1. roundUp rounds each share up to a whole unit
// (dollar) and the tip grows to match.
Tip tip(long long billCents, double pct, int people, bool roundUp);

// ------------------------------------------------------------ discount
struct Discount {
    long long savings = 0, afterDiscount = 0, tax = 0, finalPrice = 0;   // cents
};
Discount discount(long long priceCents, double discountPct, double taxPct);

// ------------------------------------------------------------ percent
double percentOf(double x, double y);                  // x% of y
bool whatPercent(double x, double y, double& out);     // x is out% of y (false if y = 0)
bool percentChange(double from, double to, double& out);   // false if from = 0

// ------------------------------------------------------------ loan
struct Loan {
    bool ok = false;           // false without an amount or a term
    int months = 0;
    long long payment = 0;     // per month, cents
    long long total = 0, interest = 0;
};
// Fixed-rate loan paid monthly; the term is rounded to whole months.
Loan loan(long long principalCents, double annualPct, double years);

// ------------------------------------------------------------ units
struct Unit {
    const char* name;     // "Kilometers"
    const char* symbol;   // "km"
    double factor;        // size in the category's base unit (unused for temperature)
};
struct Category {
    const char* name;
    const Unit* units;
    int count;
    int defFrom, defTo;   // a useful first pair (km -> mi)
};
int categoryCount();
const Category& category(int i);   // clamped
constexpr int kTemperature = 3;    // category index converted by formula, not by factor
double convert(int cat, int from, int to, double v);

// ------------------------------------------------------------ dates
// "3 weeks 2 days", "1 week", "5 days" (sign ignored).
std::string weeksDays(long days);
// Calendar years, months and days between two packed dates: "1 year 2 months 3 days".
std::string calendarSpanText(int a, int b);

} // namespace calcm
