// Host-side unit tests for the Expenses app's money math. Run: tools/test.sh
#include "apps/ExpenseMath.hpp"
#include <cstdio>

int fails = 0;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static Expense ex(int id, int date, long long cents, int cat, bool income = false, const char* note = "")
{
    Expense e;
    e.id = id; e.date = date; e.cents = cents; e.category = cat; e.income = income; e.note = note;
    return e;
}

int main()
{
    using namespace money;

    // Formatting
    CHECK(formatPlain(0) == "0.00");
    CHECK(formatPlain(5) == "0.05");
    CHECK(formatPlain(123456) == "1,234.56");
    CHECK(formatPlain(100000000) == "1,000,000.00");
    CHECK(formatPlain(99999) == "999.99");
    CHECK(formatPlain(-123456) == "-1,234.56");
    CHECK(format(123456, "$") == "$1,234.56");
    CHECK(format(-500, "$") == "-$5.00");
    CHECK(format(500, "$", true) == "+$5.00");
    CHECK(format(0, "$", true) == "$0.00");
    CHECK(format(1200, "kr") == "kr 12.00");
    CHECK(format(1200, "\u20AC") == "\u20AC12.00");
    CHECK(formatWhole(123450, "$") == "$1,235");
    CHECK(formatWhole(123449, "$") == "$1,234");
    CHECK(formatWhole(0, "$") == "$0");

    // Amount entry
    AmountInput a;
    CHECK(a.cents() == 0 && a.display("$") == "$0");
    for (char c : std::string("1234")) a.press(c);
    CHECK(a.cents() == 123400 && a.display("$") == "$1,234");
    CHECK(a.press('.'));
    CHECK(!a.press('.'));                         // one point only
    CHECK(a.display("$") == "$1,234." && a.cents() == 123400);
    CHECK(a.press('5') && a.cents() == 123450);
    CHECK(a.press('6') && a.cents() == 123456);
    CHECK(!a.press('7'));                         // two decimals at most
    CHECK(a.backspace() && a.cents() == 123450);
    a.clear();
    CHECK(a.press('.') && a.text() == "0.");     // a bare point starts "0."
    CHECK(a.press('5') && a.cents() == 50);
    CHECK(a.backspace() && a.backspace() && a.text().empty());   // "0." backs out entirely
    a.press('0');
    a.press('0');
    CHECK(a.text() == "0");                       // no leading zeros
    a.press('7');
    CHECK(a.text() == "7");
    a.clear();
    for (int i = 0; i < 9; i++) a.press('9');
    CHECK(a.cents() == 999999900LL);              // 7 whole digits at most
    a.setCents(1250);
    CHECK(a.text() == "12.5" && a.cents() == 1250);
    a.setCents(1205);
    CHECK(a.text() == "12.05" && a.cents() == 1205);
    a.setCents(1200);
    CHECK(a.text() == "12" && a.cents() == 1200);
    a.setCents(0);
    CHECK(a.text().empty());
    CHECK(!a.press('x'));

    // Month totals, six-month chart
    std::vector<Expense> v = {
        ex(1, 20261201, 1250, 0),                 // Food
        ex(2, 20261201, 300, 1),                  // Transport
        ex(3, 20261216, 10000, 3),                // Bills
        ex(4, 20261215, 250000, 0, true),         // income
        ex(5, 20261130, 999, 0),                  // November
        ex(6, 20260710, 100, 2),                  // July
        ex(7, 20261216, 450, 0, false, "Lunch, with \"Sam\""),
        ex(8, 20270105, 700, 4),                  // January
    };
    MonthTotals t = totalsFor(v, 2026, 12);
    CHECK(t.spent == 1250 + 300 + 10000 + 450);
    CHECK(t.income == 250000);
    CHECK(t.byCategory[0] == 1700 && t.byCategory[1] == 300 && t.byCategory[3] == 10000 && t.byCategory[2] == 0);
    CHECK(t.entries == 5);
    std::vector<long long> six = spentByMonth(v, 2027, 1, 6);   // Aug..Jan: July just outside
    CHECK(six.size() == 6);
    CHECK(six[5] == 700 && six[4] == 12000 && six[3] == 999 && six[0] == 0);
    six = spentByMonth(v, 2026, 12, 6);  // Jul..Dec
    CHECK(six[0] == 100 && six[4] == 999 && six[5] == 12000);

    // Budget
    BudgetStatus b = budgetStatus(0, 500, 2026, 12, 20261216);
    CHECK(!b.hasBudget);
    b = budgetStatus(50000, 12000, 2026, 12, 20261216);   // 16 days left including today
    CHECK(b.hasBudget && b.left == 38000 && b.daysLeft == 16 && b.perDay == 2375 && b.percentUsed == 24);
    b = budgetStatus(50000, 60000, 2026, 12, 20261216);
    CHECK(b.left == -10000 && b.perDay == 0 && b.percentUsed == 120);
    b = budgetStatus(50000, 12000, 2026, 11, 20261216);   // past month
    CHECK(b.daysLeft == 0 && b.perDay == 0 && b.left == 38000);
    b = budgetStatus(31000, 0, 2027, 1, 20261216);        // month ahead: all 31 days
    CHECK(b.daysLeft == 31 && b.perDay == 1000);
    b = budgetStatus(10000, 0, 2026, 12, 20261231);       // last day
    CHECK(b.daysLeft == 1 && b.perDay == 10000);
    b = budgetStatus(100, 0, 2026, 12, 20261201);         // rounds down
    CHECK(b.daysLeft == 31 && b.perDay == 3);

    // Grouping by day
    std::vector<DayRow> rows = groupByDay(v, 2026, 12);
    CHECK(rows.size() == 5 + 3);   // 5 entries, 3 days
    CHECK(rows[0].header && rows[0].date == 20261216 && rows[0].spent == 10450 && rows[0].income == 0);
    CHECK(!rows[1].header && v[rows[1].index].id == 7);   // newest added first
    CHECK(v[rows[2].index].id == 3);
    CHECK(rows[3].header && rows[3].date == 20261215 && rows[3].income == 250000 && rows[3].spent == 0);
    CHECK(rows[5].header && rows[5].date == 20261201 && rows[5].spent == 1550);
    CHECK(groupByDay(v, 2025, 1).empty());

    // CSV
    CHECK(csvField("plain") == "plain");
    CHECK(csvField("a,b") == "\"a,b\"");
    CHECK(csvField("say \"hi\"") == "\"say \"\"hi\"\"\"");
    CHECK(csvField("two\nlines") == "\"two\nlines\"");
    const std::vector<std::string> names = {"Food", "Transport", "Shopping", "Bills", "Fun", "Health", "Other"};
    const std::string csv = toCsv(v, 2026, 12, names);
    const std::string want =
        "Date,Type,Category,Amount,Note\r\n"
        "2026-12-01,Expense,Food,12.50,\r\n"
        "2026-12-01,Expense,Transport,3.00,\r\n"
        "2026-12-15,Income,,2500.00,\r\n"
        "2026-12-16,Expense,Bills,100.00,\r\n"
        "2026-12-16,Expense,Food,4.50,\"Lunch, with \"\"Sam\"\"\"\r\n";
    CHECK(csv == want);
    if (csv != want) printf("%s", csv.c_str());
    CHECK(toCsv(v, 2020, 1, names) == "Date,Type,Category,Amount,Note\r\n");

    if (fails) { printf("expense_test: %d failure(s)\n", fails); return 1; }
    printf("expense_test: all passed\n");
    return 0;
}
