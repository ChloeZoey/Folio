// Host-side unit tests for the Lists app logic. Run: tools/test.sh
#include "apps/ListMath.hpp"
#include <cstdio>

using namespace listmath;
int fails = 0;

void qtyCase(const char* typed, const char* wantText, int wantQty)
{
    int q = -1;
    const std::string t = parseQty(typed, q);
    if (t == wantText && q == wantQty) return;
    fails++;
    printf("FAIL parseQty(\"%s\"): got \"%s\" %d, want \"%s\" %d\n", typed, t.c_str(), q, wantText, wantQty);
}

std::vector<Item> make(const char* spec)   // "ab.c" = open a, b; checked c (each a letter)
{
    std::vector<Item> v;
    bool done = false;
    int id = 1;
    for (const char* p = spec; *p; p++) {
        if (*p == '.') { done = true; continue; }
        Item x;
        x.id = id++;
        x.text = std::string(1, *p);
        x.done = done;
        v.push_back(x);
    }
    return v;
}

std::string text(const std::vector<Item>& v)
{
    std::string s;
    for (const Item& x : v) s += x.done ? (char)(x.text[0] - 32) : x.text[0];   // checked in capitals
    return s;
}

void expect(const char* what, const std::string& got, const char* want)
{
    if (got == want) return;
    fails++;
    printf("FAIL %s: got \"%s\", want \"%s\"\n", what, got.c_str(), want);
}

std::string shown(const std::vector<Item>& v, const std::vector<Row>& rs)
{
    std::string s;
    for (const Row& r : rs) s += r.kind == Row::DoneHeader ? '|' : (v[r.item].done ? (char)(v[r.item].text[0] - 32) : v[r.item].text[0]);
    return s;
}

int main()
{
    qtyCase("Eggs", "Eggs", 0);
    qtyCase("  2x Eggs ", "Eggs", 2);
    qtyCase("2 x eggs", "eggs", 2);
    qtyCase("12X Rolls", "Rolls", 12);
    qtyCase("3\xC3\x97Lemons", "Lemons", 3);
    qtyCase("3 \xC3\x97 Lemons", "Lemons", 3);
    qtyCase("Lemons x3", "Lemons", 3);
    qtyCase("Lemons \xC3\x97 4", "Lemons", 4);
    qtyCase("1x Bread", "Bread", 0);
    qtyCase("2xl shirt", "2xl shirt", 0);
    qtyCase("2 eggs", "2 eggs", 0);
    qtyCase("Box2", "Box2", 0);
    qtyCase("2x", "2x", 0);
    qtyCase("x2", "x2", 0);
    qtyCase("7 up", "7 up", 0);
    qtyCase("1000x Rice", "1000x Rice", 0);
    expect("withQty", withQty("Eggs", 2), "2x Eggs");
    expect("withQty none", withQty("Eggs", 0), "Eggs");
    {
        int q;
        const std::string t = parseQty(withQty("Eggs", 6), q);
        if (t != "Eggs" || q != 6) { fails++; printf("FAIL round trip\n"); }
    }

    // Rows: open, header, done.
    auto v = make("ab.cd");
    v[0].done = true;   // A checked, b open, C and D checked
    expect("rows", shown(v, rows(v, false, false)), "b|ACD");
    expect("rows collapsed", shown(v, rows(v, true, false)), "b|");
    expect("rows hidden", shown(v, rows(v, false, true)), "b");
    expect("rows keep open", shown(v, rows(v, false, false, 1)), "Ab|CD");
    expect("rows none done", shown(make("abc"), rows(make("abc"), false, false)), "abc");
    if (doneCount(v) != 3 || openCount(v) != 1) { fails++; printf("FAIL counts\n"); }

    // Moving open items leaves checked ones in place.
    v = make("abc.de");
    expect("move down", (moveOpen(v, 0, 2), text(v)), "bcaDE");
    expect("move up", (moveOpen(v, 2, 0), text(v)), "abcDE");
    v = make("axbc");
    v[1].done = true;
    expect("move past checked", (moveOpen(v, 0, 2), text(v)), "bXca");
    expect("move clamped", (moveOpen(v, 0, 99), text(v)), "cXab");
    if (moveOpen(v, 5, 0) != -1) { fails++; printf("FAIL move out of range\n"); }
    if (moveOpen(v, 1, 1) != 1) { fails++; printf("FAIL move in place\n"); }

    v = make("ab.cd");
    uncheckAll(v);
    expect("uncheck all", text(v), "abcd");
    v = make("ab.cd");
    const int removed = clearChecked(v);
    expect("clear checked", text(v), "ab");
    if (removed != 2) { fails++; printf("FAIL clear count %d\n", removed); }
    if (nextId(make("abc")) != 4 || nextId({}) != 1) { fails++; printf("FAIL nextId\n"); }

    if (guessIcon("Groceries") != IconCart || guessIcon("Packing for Lisbon") != IconSuitcase ||
        guessIcon("Christmas presents") != IconGift || guessIcon("Books to read") != IconList) {
        fails++;
        printf("FAIL guessIcon\n");
    }

    if (fails) { printf("lists_test: %d failure(s)\n", fails); return 1; }
    printf("lists_test: all passed\n");
    return 0;
}
