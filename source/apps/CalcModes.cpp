#include "apps/CalcModes.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "apps/TrackerMath.hpp"

namespace calcm {

namespace {

// Rounds half away from zero; the nudge keeps 2.675 (stored as 2.67499...)
// from rounding down after a multiplication.
long long roundHalf(double x)
{
    return std::llround(x + (x >= 0 ? 1e-9 : -1e-9));
}

long long ceilDiv(long long a, long long b)
{
    return a <= 0 ? -((-a) / b) : (a + b - 1) / b;
}

// "1234567" -> "1,234,567"
std::string group(const std::string& digits)
{
    std::string out;
    const int n = (int)digits.size();
    for (int i = 0; i < n; i++) {
        if (i > 0 && (n - i) % 3 == 0) out += ',';
        out += digits[i];
    }
    return out;
}

// A plain decimal string ("-1234.50") with grouping and trailing zeros dropped.
std::string tidy(std::string s)
{
    std::string sign;
    if (!s.empty() && s[0] == '-') { sign = "-"; s.erase(0, 1); }
    std::string frac;
    const size_t dot = s.find('.');
    if (dot != std::string::npos) {
        frac = s.substr(dot + 1);
        s.erase(dot);
        while (!frac.empty() && frac.back() == '0') frac.pop_back();
    }
    if (s.empty()) s = "0";
    if (s == "0" && frac.empty()) sign.clear();   // no "-0"
    return sign + group(s) + (frac.empty() ? "" : "." + frac);
}

int maxDecimals(Kind kind)
{
    switch (kind) {
    case Kind::Money: return 2;
    case Kind::Percent: return 3;
    case Kind::Count: return 0;
    case Kind::Number: return 6;
    }
    return 0;
}

const Unit kLength[] = {
    {"Millimeters", "mm", 0.001}, {"Centimeters", "cm", 0.01}, {"Meters", "m", 1},
    {"Kilometers", "km", 1000}, {"Inches", "in", 0.0254}, {"Feet", "ft", 0.3048},
    {"Yards", "yd", 0.9144}, {"Miles", "mi", 1609.344}, {"Nautical miles", "nmi", 1852},
};
const Unit kWeight[] = {
    {"Milligrams", "mg", 1e-6}, {"Grams", "g", 0.001}, {"Kilograms", "kg", 1},
    {"Metric tons", "t", 1000}, {"Ounces", "oz", 0.028349523125}, {"Pounds", "lb", 0.45359237},
    {"Stones", "st", 6.35029318}, {"US tons", "ton", 907.18474},
};
const Unit kVolume[] = {
    {"Milliliters", "mL", 0.001}, {"Liters", "L", 1}, {"Teaspoons (US)", "tsp", 0.00492892159375},
    {"Tablespoons (US)", "tbsp", 0.01478676478125}, {"Fluid ounces (US)", "fl oz", 0.0295735295625},
    {"Cups (US)", "cup", 0.2365882365}, {"Pints (US)", "pt", 0.473176473},
    {"Quarts (US)", "qt", 0.946352946}, {"Gallons (US)", "gal", 3.785411784},
};
const Unit kTemperatureUnits[] = {
    {"Celsius", "\u00B0C", 1}, {"Fahrenheit", "\u00B0F", 1}, {"Kelvin", "K", 1},
};
const Unit kSpeed[] = {
    {"Meters per second", "m/s", 1}, {"Kilometers per hour", "km/h", 1 / 3.6},
    {"Miles per hour", "mph", 0.44704}, {"Knots", "kn", 1852.0 / 3600}, {"Feet per second", "ft/s", 0.3048},
};
const Unit kArea[] = {
    {"Square centimeters", "cm\u00B2", 1e-4}, {"Square meters", "m\u00B2", 1}, {"Hectares", "ha", 1e4},
    {"Square kilometers", "km\u00B2", 1e6}, {"Square inches", "in\u00B2", 0.00064516},
    {"Square feet", "ft\u00B2", 0.09290304}, {"Square yards", "yd\u00B2", 0.83612736},
    {"Acres", "ac", 4046.8564224}, {"Square miles", "mi\u00B2", 2589988.110336},
};

#define N(a) (int)(sizeof(a) / sizeof(a[0]))
const Category kCategories[] = {
    {"Length", kLength, N(kLength), 3, 7},                  // km -> mi
    {"Weight", kWeight, N(kWeight), 2, 5},                  // kg -> lb
    {"Volume", kVolume, N(kVolume), 1, 8},                  // L -> gal
    {"Temperature", kTemperatureUnits, N(kTemperatureUnits), 0, 1},   // C -> F
    {"Speed", kSpeed, N(kSpeed), 1, 2},                     // km/h -> mph
    {"Area", kArea, N(kArea), 1, 5},                        // m2 -> ft2
};
static_assert(kTemperature == 3, "temperature is converted by formula");

std::string plural(long n, const char* one)
{
    return std::to_string(n) + " " + one + (n == 1 ? "" : "s");
}

} // namespace

// ------------------------------------------------------------ fields

bool typeChar(std::string& text, char c, Kind kind)
{
    const bool neg = !text.empty() && text[0] == '-';
    std::string body = neg ? text.substr(1) : text;
    if (kind == Kind::Count) {
        if (c < '0' || c > '9' || body.size() >= 3) return false;
        if (body.empty() && c == '0') return false;   // no 0 people
        text = body + c;
        return true;
    }
    const size_t dot = body.find('.');
    if (c == '.') {
        if (dot != std::string::npos) return false;
        if (body.empty()) body = "0";
        body += '.';
    } else if (c >= '0' && c <= '9') {
        if (body.size() >= 12) return false;
        if (dot != std::string::npos && (int)(body.size() - dot - 1) >= maxDecimals(kind)) return false;
        if (body == "0") body.clear();
        body += c;
    } else {
        return false;
    }
    text = (neg ? "-" : "") + body;
    return true;
}

void backspace(std::string& text)
{
    if (!text.empty()) text.pop_back();
    if (text == "-") text.clear();
}

bool toggleSign(std::string& text, Kind kind)
{
    if (kind != Kind::Number) return false;
    if (!text.empty() && text[0] == '-') text.erase(0, 1);
    else text.insert(0, "-");
    return true;
}

double parse(const std::string& text, double def)
{
    if (text.empty() || text == "-" || text == ".") return def;
    char* end = nullptr;
    const double v = std::strtod(text.c_str(), &end);
    return end == text.c_str() ? def : v;
}

long long parseCents(const std::string& text)
{
    size_t i = 0;
    const bool neg = !text.empty() && text[0] == '-';
    if (neg) i++;
    long long whole = 0;
    for (; i < text.size() && text[i] >= '0' && text[i] <= '9'; i++) whole = whole * 10 + (text[i] - '0');
    int frac[3] = {0, 0, 0};
    if (i < text.size() && text[i] == '.') {
        i++;
        for (int k = 0; k < 3 && i < text.size() && text[i] >= '0' && text[i] <= '9'; k++, i++) frac[k] = text[i] - '0';
    }
    long long cents = whole * 100 + frac[0] * 10 + frac[1] + (frac[2] >= 5 ? 1 : 0);
    return neg ? -cents : cents;
}

// ------------------------------------------------------------ formatting

std::string money(long long cents)
{
    const bool neg = cents < 0;
    const long long a = neg ? -cents : cents;
    char frac[4];
    snprintf(frac, sizeof frac, "%02lld", a % 100);
    return std::string(neg ? "-$" : "$") + group(std::to_string(a / 100)) + "." + frac;
}

std::string number(double v, int maxDecimals)
{
    if (!std::isfinite(v)) return "\u2013";
    char buf[64];
    snprintf(buf, sizeof buf, "%.*f", maxDecimals, v);
    return tidy(buf);
}

std::string sig(double v, int digits)
{
    if (!std::isfinite(v)) return "\u2013";
    if (v == 0) return "0";
    const double a = std::fabs(v);
    if (a >= 1e12 || a < 1e-6) {
        char buf[64];
        snprintf(buf, sizeof buf, "%.*e", digits - 1, v);
        std::string s = buf;
        const size_t e = s.find('e');
        std::string mant = s.substr(0, e);
        const int exp = std::atoi(s.c_str() + e + 1);
        if (mant.find('.') != std::string::npos) {
            while (mant.back() == '0') mant.pop_back();
            if (mant.back() == '.') mant.pop_back();
        }
        return mant + "e" + std::to_string(exp);
    }
    const int mag = (int)std::floor(std::log10(a));
    int dec = digits - 1 - mag;
    if (dec < 0) dec = 0;
    if (dec > 9) dec = 9;
    return number(v, dec);
}

std::string percent(double v, int maxDecimals)
{
    return number(v, maxDecimals) + "%";
}

std::string signedPercent(double v)
{
    const std::string s = number(v, 2);
    return (v > 0 && s != "0" ? "+" : "") + s + "%";
}

// ------------------------------------------------------------ tip, discount

Tip tip(long long billCents, double pct, int people, bool roundUp)
{
    Tip t;
    if (people < 1) people = 1;
    if (billCents < 0) billCents = 0;
    t.tip = roundHalf(billCents * pct / 100.0);
    t.total = billCents + t.tip;
    t.each = ceilDiv(t.total, people);
    if (roundUp) {
        t.each = ceilDiv(t.each, 100) * 100;
        t.total = t.each * people;
        t.tip = t.total - billCents;
    }
    t.effectivePct = billCents > 0 ? t.tip * 100.0 / billCents : pct;
    return t;
}

Discount discount(long long priceCents, double discountPct, double taxPct)
{
    Discount d;
    if (discountPct < 0) discountPct = 0;
    if (discountPct > 100) discountPct = 100;
    d.savings = roundHalf(priceCents * discountPct / 100.0);
    d.afterDiscount = priceCents - d.savings;
    d.tax = roundHalf(d.afterDiscount * taxPct / 100.0);
    d.finalPrice = d.afterDiscount + d.tax;
    return d;
}

// ------------------------------------------------------------ percent

double percentOf(double x, double y) { return x * y / 100.0; }

bool whatPercent(double x, double y, double& out)
{
    if (y == 0) return false;
    out = x / y * 100.0;
    return true;
}

bool percentChange(double from, double to, double& out)
{
    if (from == 0) return false;
    out = (to - from) / std::fabs(from) * 100.0;
    return true;
}

// ------------------------------------------------------------ loan

Loan loan(long long principalCents, double annualPct, double years)
{
    Loan l;
    const long long n = std::llround(years * 12);
    if (principalCents <= 0 || n <= 0 || n > 1200 || annualPct < 0) return l;
    l.ok = true;
    l.months = (int)n;
    const double r = annualPct / 1200.0;
    if (r == 0) {
        l.payment = ceilDiv(principalCents, n);
        l.total = principalCents;
        l.interest = 0;
        return l;
    }
    const double p = principalCents * r / (1 - std::pow(1 + r, -(double)n));
    l.payment = roundHalf(p);
    l.total = l.payment * n;
    l.interest = l.total - principalCents;
    return l;
}

// ------------------------------------------------------------ units

int categoryCount() { return N(kCategories); }

const Category& category(int i)
{
    if (i < 0) i = 0;
    if (i >= categoryCount()) i = categoryCount() - 1;
    return kCategories[i];
}

double convert(int cat, int from, int to, double v)
{
    const Category& c = category(cat);
    if (from < 0 || from >= c.count || to < 0 || to >= c.count) return v;
    if (cat == kTemperature) {
        double celsius = v;
        if (from == 1) celsius = (v - 32) * 5.0 / 9.0;
        else if (from == 2) celsius = v - 273.15;
        if (to == 1) return celsius * 9.0 / 5.0 + 32;
        if (to == 2) return celsius + 273.15;
        return celsius;
    }
    return v * c.units[from].factor / c.units[to].factor;
}

// ------------------------------------------------------------ dates

std::string weeksDays(long days)
{
    if (days < 0) days = -days;
    const long w = days / 7, d = days % 7;
    if (w == 0) return plural(d, "day");
    if (d == 0) return plural(w, "week");
    return plural(w, "week") + " " + plural(d, "day");
}

std::string calendarSpanText(int a, int b)
{
    const tracker::Span s = tracker::calendarSpan(a, b);
    std::string out;
    auto part = [&](int n, const char* one) {
        if (n == 0) return;
        if (!out.empty()) out += " ";
        out += plural(n, one);
    };
    part(s.years, "year");
    part(s.months, "month");
    part(s.days, "day");
    return out.empty() ? "0 days" : out;
}

} // namespace calcm
