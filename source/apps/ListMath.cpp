#include "apps/ListMath.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace listmath {

namespace {
const char kTimes[] = "\xC3\x97";   // ×

std::string trim(const std::string& s)
{
    size_t a = 0, b = s.size();
    while (a < b && isspace((unsigned char)s[a])) a++;
    while (b > a && isspace((unsigned char)s[b - 1])) b--;
    return s.substr(a, b - a);
}

bool isDigit(char c) { return c >= '0' && c <= '9'; }

// Reads 1-3 digits at s[i]; returns the number (0 if none) and moves i past them.
int digits(const std::string& s, size_t& i)
{
    const size_t start = i;
    while (i < s.size() && isDigit(s[i]) && i - start < 4) i++;
    if (i == start || i - start > 3) { i = start; return 0; }
    return atoi(s.substr(start, i - start).c_str());
}

void skipSpaces(const std::string& s, size_t& i)
{
    while (i < s.size() && s[i] == ' ') i++;
}

// An "x" (ASCII, either case) or "×" at s[i]: returns its length, or 0.
size_t timesSign(const std::string& s, size_t i)
{
    if (i < s.size() && (s[i] == 'x' || s[i] == 'X')) return 1;
    if (s.compare(i, 2, kTimes) == 0) return 2;
    return 0;
}

int clampQty(int q) { return q <= 1 ? 0 : std::min(q, kMaxQty); }
} // namespace

std::string parseQty(const std::string& typed, int& qty)
{
    qty = 0;
    const std::string s = trim(typed);
    // Leading: "2x Eggs", "2 x Eggs", "2×Eggs".
    {
        size_t i = 0;
        const int n = digits(s, i);
        if (n > 0) {
            skipSpaces(s, i);
            const size_t t = timesSign(s, i);
            // An ASCII x must stand alone ("2xl shirt" is a size, not a quantity).
            if (t && (t == 2 || i + 1 >= s.size() || s[i + 1] == ' ')) {
                const std::string rest = trim(s.substr(i + t));
                if (!rest.empty()) { qty = clampQty(n); return rest; }
            }
        }
    }
    // Trailing: "Eggs x2", "Eggs × 2".
    {
        size_t end = s.size(), i = end;
        while (i > 0 && isDigit(s[i - 1])) i--;
        if (i < end && end - i <= 3) {
            const int n = atoi(s.substr(i).c_str());
            size_t j = i;
            while (j > 0 && s[j - 1] == ' ') j--;
            size_t t = 0;
            if (j >= 1 && (s[j - 1] == 'x' || s[j - 1] == 'X')) t = 1;
            else if (j >= 2 && s.compare(j - 2, 2, kTimes) == 0) t = 2;
            // The sign must start a word: "Box2" is a name.
            if (t && n > 0 && (j - t == 0 || s[j - t - 1] == ' ')) {
                const std::string rest = trim(s.substr(0, j - t));
                if (!rest.empty()) { qty = clampQty(n); return rest; }
            }
        }
    }
    return s;
}

std::string withQty(const std::string& text, int qty)
{
    return qty > 1 ? std::to_string(qty) + "x " + text : text;
}

std::vector<Row> rows(const std::vector<Item>& items, bool collapsed, bool hidden, int keepOpenId)
{
    std::vector<Row> out;
    int done = 0;
    for (int i = 0; i < (int)items.size(); i++) {
        const bool open = !items[i].done || (keepOpenId && items[i].id == keepOpenId);
        if (open) out.push_back({Row::ItemRow, i});
        else done++;
    }
    if (done == 0 || hidden) return out;
    out.push_back({Row::DoneHeader, -1});
    if (collapsed) return out;
    for (int i = 0; i < (int)items.size(); i++)
        if (items[i].done && !(keepOpenId && items[i].id == keepOpenId)) out.push_back({Row::ItemRow, i});
    return out;
}

int doneCount(const std::vector<Item>& items)
{
    return (int)std::count_if(items.begin(), items.end(), [](const Item& x) { return x.done; });
}

int openCount(const std::vector<Item>& items) { return (int)items.size() - doneCount(items); }

int moveOpen(std::vector<Item>& items, int from, int to)
{
    std::vector<int> slots;   // where the open items are
    for (int i = 0; i < (int)items.size(); i++)
        if (!items[i].done) slots.push_back(i);
    if (from < 0 || from >= (int)slots.size()) return -1;
    to = std::clamp(to, 0, (int)slots.size() - 1);
    if (from == to) return to;
    std::vector<Item> open;
    for (int s : slots) open.push_back(items[s]);
    Item moving = open[from];
    open.erase(open.begin() + from);
    open.insert(open.begin() + to, moving);
    for (size_t k = 0; k < slots.size(); k++) items[slots[k]] = open[k];
    return to;
}

void uncheckAll(std::vector<Item>& items)
{
    for (Item& x : items) x.done = false;
}

int clearChecked(std::vector<Item>& items)
{
    const size_t before = items.size();
    items.erase(std::remove_if(items.begin(), items.end(), [](const Item& x) { return x.done; }), items.end());
    return (int)(before - items.size());
}

int nextId(const std::vector<Item>& items)
{
    int id = 1;
    for (const Item& x : items) id = std::max(id, x.id + 1);
    return id;
}

int guessIcon(const std::string& name)
{
    std::string n;
    for (char c : name) n += (char)tolower((unsigned char)c);
    static const struct { const char* word; int icon; } kWords[] = {
        {"grocer", IconCart}, {"food", IconCart}, {"supermarket", IconCart}, {"market", IconCart},
        {"pack", IconSuitcase}, {"trip", IconSuitcase}, {"travel", IconSuitcase}, {"holiday", IconSuitcase},
        {"vacation", IconSuitcase}, {"camping", IconSuitcase},
        {"gift", IconGift}, {"present", IconGift}, {"christmas", IconGift}, {"birthday", IconGift},
        {"party", IconStar}, {"wish", IconStar},
        {"shop", IconBag}, {"buy", IconBag}, {"mall", IconBag},
        {"home", IconHome}, {"house", IconHome}, {"chore", IconHome}, {"clean", IconHome},
        {"wedding", IconHeart}, {"love", IconHeart},
    };
    for (const auto& w : kWords)
        if (n.find(w.word) != std::string::npos) return w.icon;
    return IconList;
}

} // namespace listmath
