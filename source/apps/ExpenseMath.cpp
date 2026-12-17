#include "apps/ExpenseMath.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>

#include "core/Date.hpp"

namespace money {

namespace {

constexpr size_t kMaxWhole = 7;   // digits before the point

// "1234567" -> "1,234,567"
std::string group(const std::string& digits)
{
    std::string out;
    const size_t n = digits.size();
    for (size_t i = 0; i < n; i++) {
        if (i && (n - i) % 3 == 0) out += ',';
        out += digits[i];
    }
    return out;
}

std::string withSymbol(const std::string& number, const std::string& symbol, const char* sign)
{
    const bool wordy = !symbol.empty() && isalpha((unsigned char)symbol.back());
    return std::string(sign) + symbol + (wordy ? " " : "") + number;
}

// "1234.50", or "1,234.50" with separators.
std::string decimal(long long cents, bool separators)
{
    const bool neg = cents < 0;
    const unsigned long long a = neg ? (unsigned long long)(-(cents + 1)) + 1 : (unsigned long long)cents;
    const std::string whole = std::to_string(a / 100);
    std::string s = (separators ? group(whole) : whole) + ".";
    const int c = (int)(a % 100);
    s += (char)('0' + c / 10);
    s += (char)('0' + c % 10);
    return neg ? "-" + s : s;
}

int monthKey(int packed) { return packed / 100; }   // yyyymm

} // namespace

std::string formatPlain(long long cents) { return decimal(cents, true); }

std::string format(long long cents, const std::string& symbol, bool plus)
{
    const std::string n = formatPlain(cents < 0 ? -cents : cents);
    return withSymbol(n, symbol, cents < 0 ? "-" : (plus && cents > 0 ? "+" : ""));
}

std::string formatWhole(long long cents, const std::string& symbol)
{
    const bool neg = cents < 0;
    const long long a = neg ? -cents : cents;
    return withSymbol(group(std::to_string((a + 50) / 100)), symbol, neg ? "-" : "");
}

// ------------------------------------------------------------ AmountInput

void AmountInput::setCents(long long cents)
{
    text_.clear();
    if (cents <= 0) return;
    text_ = std::to_string(cents / 100);
    if (cents % 100) {
        const int c = (int)(cents % 100);
        text_ += '.';
        text_ += (char)('0' + c / 10);
        if (c % 10) text_ += (char)('0' + c % 10);
    }
}

bool AmountInput::press(char key)
{
    const size_t dot = text_.find('.');
    if (key == '.') {
        if (dot != std::string::npos) return false;
        text_ += text_.empty() ? "0." : ".";
        return true;
    }
    if (key < '0' || key > '9') return false;
    if (dot != std::string::npos) {
        if (text_.size() - dot - 1 >= 2) return false;   // two decimals at most
        text_ += key;
        return true;
    }
    if (text_ == "0") {   // no leading zeros
        text_ = std::string(1, key);
        return true;
    }
    if (text_.size() >= kMaxWhole) return false;
    text_ += key;
    return true;
}

bool AmountInput::backspace()
{
    if (text_.empty()) return false;
    text_.pop_back();
    if (text_ == "0") text_.clear();   // "0." minus the point
    return true;
}

long long AmountInput::cents() const
{
    long long whole = 0, frac = 0;
    const size_t dot = text_.find('.');
    for (size_t i = 0; i < text_.size() && i < dot; i++) whole = whole * 10 + (text_[i] - '0');
    if (dot != std::string::npos) {
        int digits = 0;
        for (size_t i = dot + 1; i < text_.size() && digits < 2; i++, digits++) frac = frac * 10 + (text_[i] - '0');
        if (digits == 1) frac *= 10;
    }
    return whole * 100 + frac;
}

std::string AmountInput::display(const std::string& symbol) const
{
    if (text_.empty()) return withSymbol("0", symbol, "");
    const size_t dot = text_.find('.');
    std::string out = group(text_.substr(0, dot));
    if (dot != std::string::npos) out += text_.substr(dot);
    return withSymbol(out, symbol, "");
}

// ----------------------------------------------------------------- months

MonthTotals totalsFor(const std::vector<Expense>& all, int year, int month)
{
    MonthTotals t;
    const int key = year * 100 + month;
    for (const Expense& e : all) {
        if (monthKey(e.date) != key) continue;
        t.entries++;
        if (e.income) {
            t.income += e.cents;
        } else {
            t.spent += e.cents;
            t.byCategory[std::clamp(e.category, 0, kExpenseCategories - 1)] += e.cents;
        }
    }
    return t;
}

std::vector<long long> spentByMonth(const std::vector<Expense>& all, int year, int month, int count)
{
    std::vector<long long> out(count > 0 ? count : 0, 0);
    if (count <= 0) return out;
    // Month index (months since year 0) of the first bar.
    const int last = year * 12 + (month - 1), first = last - count + 1;
    for (const Expense& e : all) {
        if (e.income) continue;
        const date::Ymd d = date::unpack(e.date);
        const int m = d.y * 12 + (d.m - 1);
        if (m >= first && m <= last) out[m - first] += e.cents;
    }
    return out;
}

BudgetStatus budgetStatus(long long budget, long long spent, int year, int month, int today)
{
    BudgetStatus s;
    if (budget <= 0) return s;
    s.hasBudget = true;
    s.left = budget - spent;
    const long long pct = spent * 100 / budget;
    s.percentUsed = (int)std::min<long long>(pct, 999);
    const int dim = date::daysInMonth(year, month);
    const int key = year * 100 + month, todayKey = monthKey(today);
    if (key == todayKey) s.daysLeft = dim - today % 100 + 1;
    else if (key > todayKey) s.daysLeft = dim;
    else s.daysLeft = 0;
    if (s.daysLeft > 0 && s.left > 0) s.perDay = s.left / s.daysLeft;   // rounded down: never promises too much
    return s;
}

// ---------------------------------------------------------------- the list

std::vector<DayRow> groupByDay(const std::vector<Expense>& all, int year, int month)
{
    const int key = year * 100 + month;
    std::vector<int> idx;
    for (int i = 0; i < (int)all.size(); i++)
        if (monthKey(all[i].date) == key) idx.push_back(i);
    // Newest day first; within a day the latest added (highest id) first.
    std::stable_sort(idx.begin(), idx.end(), [&](int a, int b) {
        if (all[a].date != all[b].date) return all[a].date > all[b].date;
        return all[a].id > all[b].id;
    });
    std::vector<DayRow> rows;
    size_t header = 0;
    for (int i : idx) {
        const Expense& e = all[i];
        if (rows.empty() || rows[header].date != e.date) {
            DayRow h;
            h.header = true;
            h.date = e.date;
            rows.push_back(h);
            header = rows.size() - 1;
        }
        if (e.income) rows[header].income += e.cents;
        else rows[header].spent += e.cents;
        DayRow r;
        r.date = e.date;
        r.index = i;
        rows.push_back(r);
    }
    return rows;
}

// ---------------------------------------------------------------- CSV

std::string csvField(const std::string& s)
{
    if (s.find_first_of(",\"\r\n") == std::string::npos) return s;
    std::string out = "\"";
    for (char c : s) {
        if (c == '"') out += '"';
        out += c;
    }
    return out + "\"";
}

std::string toCsv(const std::vector<Expense>& all, int year, int month, const std::vector<std::string>& names)
{
    const int key = year * 100 + month;
    std::vector<int> idx;
    for (int i = 0; i < (int)all.size(); i++)
        if (monthKey(all[i].date) == key) idx.push_back(i);
    std::stable_sort(idx.begin(), idx.end(), [&](int a, int b) {
        if (all[a].date != all[b].date) return all[a].date < all[b].date;
        return all[a].id < all[b].id;
    });
    std::string out = "Date,Type,Category,Amount,Note\r\n";
    char d[16];
    for (int i : idx) {
        const Expense& e = all[i];
        const date::Ymd y = date::unpack(e.date);
        snprintf(d, sizeof d, "%04d-%02d-%02d", y.y, y.m, y.d);
        const int c = std::clamp(e.category, 0, kExpenseCategories - 1);
        const std::string cat = e.income ? "" : (c < (int)names.size() ? names[c] : "");
        out += std::string(d) + "," + (e.income ? "Income" : "Expense") + "," + csvField(cat) + "," +
               decimal(e.cents, false) + "," + csvField(e.note) + "\r\n";
    }
    return out;
}

} // namespace money
