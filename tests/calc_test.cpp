// Host-side unit tests for the calculator engine. Run: tools/test.sh
#include "apps/CalcEngine.hpp"
#include <cstdio>
#include <cmath>
int fails = 0;
void t(const char* e, double want, bool deg = true) {
    auto r = calc::evaluate(e, 42, deg);
    bool ok = r.ok && fabs(r.value - want) < 1e-9 * (1 + fabs(want));
    if (!ok) { fails++; printf("FAIL %-20s got %s %.12g want %.12g\n", e, r.ok ? "" : r.error.c_str(), r.value, want); }
}
void err(const char* e, const char* msg) {
    auto r = calc::evaluate(e, 0, true);
    if (r.ok || r.error != msg) { fails++; printf("FAIL %-20s expected error %s, got %s %g\n", e, msg, r.ok ? "ok" : r.error.c_str(), r.value); }
}
int main() {
    t("1+2×3", 7); t("(1+2)×3", 9); t("2^3^2", 512); t("−2^2", -4); t("2π", 2*M_PI);
    t("3(4)", 12); t("(1)(2)", 2); t("50%", 0.5); t("200×10%", 20); t("√9", 3); t("√9+1", 4);
    t("sin(30", 0.5); t("sin(30)+cos(60)", 1); t("cos(90)", 0); t("tan(45)", 1); t("ln(e)", 1); t("log(1000)", 3);
    t("2e", 2*M_E); t("2e3", 2*M_E*3); t("Ans+1", 43); t("1.5+.5", 2); t("10÷4", 2.5); t("−3−−2", -1);
    t("sin(π÷2)", 1, false); t("asin(1)", 90); t("2(3+4)5", 70); t("1−2−3", -4); t("8÷2÷2", 2);
    t("sqrt(16)+1", 5); t("2sqrt(9", 6); t("5-3", 2); t("-3*-2", 6); t("sqrt(2)sqrt(2)", 2);
    err("sqrt(-4)", "Math error");
    err("1÷0", "Divide by zero"); err("√(−1)", "Math error"); err("1+", "Syntax error"); err("ln(0)", "Math error");
    err("tan(90)", "Math error"); err("(1+2))", "Syntax error"); err("1..2", "Syntax error");
    printf("format: %s %s %s %s %s\n", calc::format(0.1+0.2).c_str(), calc::format(1e12*1.5).c_str(),
           calc::format(-2.5).c_str(), calc::format(1.0/3).c_str(), calc::format(123456789012.0).c_str());
    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}
