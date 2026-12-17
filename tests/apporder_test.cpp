// Host-side unit tests for the launcher order. Run: tools/test.sh
#include "apps/AppOrderMath.hpp"
#include <cstdio>

using namespace appOrder;
int fails = 0;
void expect(const char* what, const std::vector<int>& got, const std::vector<int>& want)
{
    if (got == want) return;
    fails++;
    printf("FAIL %s: got", what);
    for (int v : got) printf(" %d", v);
    printf(", want");
    for (int v : want) printf(" %d", v);
    printf("\n");
}
int main()
{
    const std::vector<std::string> cat = {"Clock", "Timer", "Notes", "Voice"};
    expect("empty = catalog", resolve({}, cat), {0, 1, 2, 3});
    expect("full custom", resolve({"Voice", "Notes", "Timer", "Clock"}, cat), {3, 2, 1, 0});
    expect("new apps appended", resolve({"Notes", "Clock"}, cat), {2, 0, 1, 3});
    expect("unknown skipped", resolve({"Gone", "Voice", "Old"}, cat), {3, 0, 1, 2});
    expect("repeats skipped, case ignored", resolve({"timer", "TIMER", "clock"}, cat), {1, 0, 2, 3});

    std::vector<int> o = {0, 1, 2, 3, 4};
    move(o, 0, 3);
    expect("move forward", o, {1, 2, 3, 0, 4});
    move(o, 4, 0);
    expect("move back", o, {4, 1, 2, 3, 0});
    const int at = move(o, 1, 99);
    expect("move clamped", o, {4, 2, 3, 0, 1});
    if (at != 4) { fails++; printf("FAIL clamped position %d\n", at); }
    if (!isIdentity({0, 1, 2}) || isIdentity({1, 0})) { fails++; printf("FAIL isIdentity\n"); }

    if (fails) { printf("apporder_test: %d failure(s)\n", fails); return 1; }
    printf("apporder_test: all passed\n");
    return 0;
}
