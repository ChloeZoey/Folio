#include "apps/CalcEngine.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace calc {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kE = 2.71828182845904523536;

class Parser {
public:
    Parser(const std::string& s, double ans, bool deg) : s_(s), ans_(ans), deg_(deg) {}

    Result run()
    {
        Result r;
        double v = expr();
        skipSpaces();
        if (!error_.empty()) { r.error = error_; return r; }
        if (pos_ < s_.size()) { r.error = "Syntax error"; return r; }
        if (std::isnan(v)) { r.error = "Math error"; return r; }
        if (std::isinf(v)) { r.error = "Overflow"; return r; }
        r.ok = true;
        r.value = v;
        return r;
    }

private:
    void skipSpaces() { while (pos_ < s_.size() && s_[pos_] == ' ') pos_++; }

    bool eat(const char* tok)
    {
        skipSpaces();
        size_t n = strlen(tok);
        if (s_.compare(pos_, n, tok) == 0) { pos_ += n; return true; }
        return false;
    }

    bool peek(const char* tok)
    {
        skipSpaces();
        return s_.compare(pos_, strlen(tok), tok) == 0;
    }

    void fail(const char* msg) { if (error_.empty()) error_ = msg; }

    // Can the next token begin a value? Used for implicit multiplication.
    bool startsPrimary()
    {
        skipSpaces();
        if (pos_ >= s_.size()) return false;
        char c = s_[pos_];
        if ((c >= '0' && c <= '9') || c == '.' || c == '(') return true;
        static const char* const kStarts[] = {"π", "e", "Ans", "√", "sin", "cos", "tan",
                                              "asin", "acos", "atan", "ln", "log", "sqrt"};
        for (const char* k : kStarts) if (peek(k)) return true;
        return false;
    }

    double expr()
    {
        double v = term();
        for (;;) {
            if (eat("+")) v += term();
            else if (eat("−") || eat("-")) v -= term();
            else return v;
        }
    }

    double term()
    {
        double v = unary();
        for (;;) {
            if (eat("×") || eat("*")) v *= unary();
            else if (eat("÷") || eat("/")) {
                double d = unary();
                if (d == 0) { fail("Divide by zero"); return 0; }
                v /= d;
            } else if (startsPrimary()) v *= unary();   // 2π, 3(4), (1)(2)
            else return v;
        }
    }

    double unary()
    {
        if (eat("−") || eat("-")) return -unary();
        if (eat("+")) return unary();
        return power();
    }

    double power()
    {
        double base = postfix();
        if (eat("^")) return pow(base, unary());
        return base;
    }

    double postfix()
    {
        double v = primary();
        while (eat("%")) v /= 100.0;
        return v;
    }

    double group()
    {
        double v = expr();
        if (!eat(")")) {
            skipSpaces();
            if (pos_ < s_.size()) fail("Syntax error");   // only allowed at the very end
        }
        return v;
    }

    double angleIn(double v) const { return deg_ ? v * kPi / 180.0 : v; }
    double angleOut(double v) const { return deg_ ? v * 180.0 / kPi : v; }

    double primary()
    {
        skipSpaces();
        if (pos_ >= s_.size()) { fail("Syntax error"); return 0; }

        char c = s_[pos_];
        if ((c >= '0' && c <= '9') || c == '.') {
            // Digits and one dot only: "e" is Euler's number here, so "2e3"
            // means 2 x e x 3, not scientific notation.
            size_t start = pos_;
            bool dot = false;
            while (pos_ < s_.size() && ((s_[pos_] >= '0' && s_[pos_] <= '9') || (s_[pos_] == '.' && !dot))) {
                if (s_[pos_] == '.') dot = true;
                pos_++;
            }
            std::string num = s_.substr(start, pos_ - start);
            if (num == "." || (pos_ < s_.size() && s_[pos_] == '.')) { fail("Syntax error"); return 0; }
            return strtod(num.c_str(), nullptr);
        }
        if (eat("(")) return group();
        if (eat("π")) return kPi;
        if (eat("Ans")) return ans_;
        if (eat("√")) {
            double v = unary();
            if (v < 0) { fail("Math error"); return 0; }
            return sqrt(v);
        }
        // Longest names first so "asin" isn't read as "a" + "sin".
        struct Fn { const char* name; int id; };
        static const Fn kFns[] = {{"asin(", 0}, {"acos(", 1}, {"atan(", 2}, {"sin(", 3},
                                  {"cos(", 4}, {"tan(", 5}, {"ln(", 6}, {"log(", 7},
                                  {"sqrt(", 8}};
        for (const Fn& f : kFns) {
            if (!eat(f.name)) continue;
            double x = group();
            switch (f.id) {
            case 0: return angleOut(asin(x));
            case 1: return angleOut(acos(x));
            case 2: return angleOut(atan(x));
            case 3: return clean(sin(angleIn(x)));
            case 4: return clean(cos(angleIn(x)));
            case 5: {
                double cv = cos(angleIn(x));
                if (fabs(cv) < 1e-12) { fail("Math error"); return 0; }
                return clean(tan(angleIn(x)));
            }
            case 6: if (x <= 0) { fail("Math error"); return 0; } return log(x);
            case 7: if (x <= 0) { fail("Math error"); return 0; } return log10(x);
            case 8: if (x < 0) { fail("Math error"); return 0; } return sqrt(x);
            }
        }
        if (eat("e")) return kE;
        fail("Syntax error");
        return 0;
    }

    // sin(180°) should be 0, not 1.2e-16.
    static double clean(double v) { return fabs(v) < 1e-12 ? 0.0 : v; }

    const std::string& s_;
    size_t pos_ = 0;
    double ans_;
    bool deg_;
    std::string error_;
};

} // namespace

Result evaluate(const std::string& expr, double ans, bool degrees)
{
    if (expr.empty()) {
        Result r;
        r.error = "Empty";
        return r;
    }
    return Parser(expr, ans, degrees).run();
}

std::string format(double v)
{
    if (v == 0) return "0";
    char buf[48];
    const double a = fabs(v);
    if (a >= 1e12 || a < 1e-6) snprintf(buf, sizeof buf, "%.6e", v);
    else snprintf(buf, sizeof buf, "%.12g", v);

    // Trim trailing zeros in the mantissa ("1.500000e+12" -> "1.5e+12").
    std::string s = buf;
    size_t e = s.find('e');
    std::string mant = s.substr(0, e), exp = e == std::string::npos ? "" : s.substr(e);
    if (mant.find('.') != std::string::npos) {
        while (!mant.empty() && mant.back() == '0') mant.pop_back();
        if (!mant.empty() && mant.back() == '.') mant.pop_back();
    }
    return mant + exp;
}

} // namespace calc
