#pragma once
// Pure money math for the Expenses app (no 3DS APIs; unit-tested on the PC in
// tests/expense_test.cpp). Money is always whole cents in a long long: no
// floating point anywhere.
//
// Dates are packed yyyymmdd (see core/Date.hpp).

#include <string>
#include <vector>

#include "core/SecureMem.hpp"

constexpr int kExpenseCategories = 7;   // Food, Transport, Shopping, Bills, Fun, Health, Other

struct Expense {
    int id = 0;
    int date = 0;            // packed yyyymmdd
    long long cents = 0;     // always positive; `income` says which way it goes
    int category = 0;        // 0..kExpenseCategories-1 (ignored for income)
    bool income = false;
    SecureString note;       // wipes itself: Expenses can be password-protected
};

namespace money {

// "1,234.56" (no symbol, always two decimals, thousands separated).
std::string formatPlain(long long cents);
// With a currency symbol: "$1,234.56", "-$5.00". A symbol that ends in a
// letter ("kr", "CHF") gets a space: "kr 12.00". `plus` writes "+" on
// positive amounts (income).
std::string format(long long cents, const std::string& symbol, bool plus = false);
// Whole units only, for tight spots (chart labels): "$1,235" (rounded half up).
std::string formatWhole(long long cents, const std::string& symbol);

// What the amount keypad has typed: digits with at most one point and two
// decimals, up to 7 digits before the point (9,999,999.99).
class AmountInput {
public:
    void clear() { text_.clear(); }
    void setCents(long long cents);      // "12.50" for 1250; empty for 0
    bool press(char key);                // '0'-'9' or '.'; false if it was refused
    bool backspace();
    long long cents() const;             // 0 when empty
    const std::string& text() const { return text_; }
    // What to show while typing: "$1,234.5" (as typed, separators added);
    // "$0" when empty.
    std::string display(const std::string& symbol) const;

private:
    std::string text_;
};

// ----------------------------------------------------------------- months
struct MonthTotals {
    long long spent = 0;
    long long income = 0;
    long long byCategory[kExpenseCategories] = {};
    int entries = 0;
};
MonthTotals totalsFor(const std::vector<Expense>& all, int year, int month);

// Spending in each of the `count` months ending with (year, month), oldest first.
std::vector<long long> spentByMonth(const std::vector<Expense>& all, int year, int month, int count);

// Budget status for a month. `today` decides whether the month is past,
// current or ahead.
struct BudgetStatus {
    bool hasBudget = false;
    long long left = 0;      // budget - spent (negative: over)
    long long perDay = 0;    // what's left per remaining day (current month; whole month ahead); 0 if over
    int daysLeft = 0;        // days remaining including today (current month), all of it ahead, 0 past
    int percentUsed = 0;     // spent / budget, 0-999
};
BudgetStatus budgetStatus(long long budget, long long spent, int year, int month, int today);

// ---------------------------------------------------------------- the list
// Entries of a month grouped by day, newest day first: a header row per day
// (with its totals), then that day's entries, newest first.
struct DayRow {
    bool header = false;
    int date = 0;
    int index = -1;            // entries: index into `all`
    long long spent = 0;       // headers: the day's totals
    long long income = 0;
};
std::vector<DayRow> groupByDay(const std::vector<Expense>& all, int year, int month);

// ---------------------------------------------------------------- CSV
// RFC 4180 field: quoted when it holds a comma, quote or line break.
std::string csvField(const std::string& s);
// "Date,Type,Category,Amount,Note" then one line per entry of the month,
// oldest first; amounts are plain decimals ("1234.50"), lines end in CRLF.
std::string toCsv(const std::vector<Expense>& all, int year, int month, const std::vector<std::string>& categoryNames);

} // namespace money
