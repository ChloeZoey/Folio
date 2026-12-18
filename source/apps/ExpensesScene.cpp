#include "apps/ExpensesScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

#include "apps/ExpenseStore.hpp"
#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/Date.hpp"
#include "core/DebugOpen.hpp"
#include "core/Sound.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "scenes/DatePickerScene.hpp"
#include "scenes/DialogScene.hpp"
#include "scenes/TextEditScene.hpp"
#include "core/AppVault.hpp"
#include "ui/Focus.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

uint32_t expenseCategoryColor(int c)
{
    // Food, Transport, Shopping, Bills, Fun, Health, Other
    static const u32 k[kExpenseCategories] = {hex(0xF0761C), hex(0x2B72D2), hex(0xD1418F), hex(0x7D4ED3),
                                              hex(0xD39B0B), hex(0xDB4343), hex(0x7F8C99)};
    return k[std::clamp(c, 0, kExpenseCategories - 1)];
}

uint32_t expenseIncomeColor() { return hex(0x23A257); }

void drawExpenseGlyph(Gfx& g, int category, float cx, float cy, float size, uint32_t fg, uint32_t bg)
{
    const float u = size / 32.0f;
    const float ox = std::round(cx - 16 * u), oy = std::round(cy - 16 * u);
    auto X = [&](float v) { return ox + v * u; };
    auto Y = [&](float v) { return oy + v * u; };
    auto R = [&](float x, float y, float w, float h, u32 c) {
        g.rect(std::round(X(x)), std::round(Y(y)), std::max(1.0f, std::round(w * u)), std::max(1.0f, std::round(h * u)), c);
    };
    auto RR = [&](float x, float y, float w, float h, float r, u32 c) { g.roundRect(X(x), Y(y), w * u, h * u, r * u, c); };
    switch (category) {
    case 0:   // Food: fork and knife
        for (int i = 0; i < 3; i++) R(7 + i * 3.5f, 4, 2, 9, fg);
        RR(7, 11, 9, 5, 2, fg);
        R(10.5f, 14, 2.5f, 14, fg);
        RR(19, 4, 6, 14, 3, fg);
        R(20.5f, 16, 3, 12, fg);
        break;
    case 1:   // Transport: a car
        RR(8, 7, 16, 10, 3, fg);
        RR(3, 13, 26, 10, 3, fg);
        RR(11, 9.5f, 10, 4, 1, bg);
        g.circle(X(9.5f), Y(23), 5 * u, bg);
        g.circle(X(22.5f), Y(23), 5 * u, bg);
        g.circle(X(9.5f), Y(23), 3.5f * u, fg);
        g.circle(X(22.5f), Y(23), 3.5f * u, fg);
        break;
    case 2:   // Shopping: a bag with a handle
        g.ring(X(16), Y(11), 3.5f * u, 5.6f * u, fg);
        RR(6, 11, 20, 18, 2.5f, fg);
        g.circle(X(12), Y(15), 1.4f * u, bg);
        g.circle(X(20), Y(15), 1.4f * u, bg);
        break;
    case 3:   // Bills: a printed bill
        RR(7, 3, 18, 26, 2.5f, fg);
        R(11, 9, 10, 2, bg);
        R(11, 14, 10, 2, bg);
        R(11, 19, 6, 2, bg);
        break;
    case 4: {   // Fun: a star
        const float kPi = 3.14159265f;
        float px[10], py[10];
        for (int i = 0; i < 10; i++) {
            const float a = -kPi / 2 + i * kPi / 5, r = (i % 2) ? 5.2f : 13.0f;
            px[i] = X(16 + std::cos(a) * r);
            py[i] = Y(17 + std::sin(a) * r);
        }
        for (int i = 0; i < 10; i += 2) g.tri(px[i], py[i], px[(i + 9) % 10], py[(i + 9) % 10], px[i + 1], py[i + 1], fg);
        for (int i = 1; i < 10; i += 2) g.tri(X(16), Y(17), px[i], py[i], px[(i + 2) % 10], py[(i + 2) % 10], fg);
        break;
    }
    case 5:   // Health: a cross
        RR(12, 5, 8, 22, 1.5f, fg);
        RR(5, 12, 22, 8, 1.5f, fg);
        break;
    case 6:   // Other: three dots
        for (int i = 0; i < 3; i++) g.circle(X(7 + i * 9), Y(16), 3.4f * u, fg);
        break;
    default:   // Income: a coin with a plus
        g.circle(X(16), Y(16), 12.5f * u, fg);
        g.ring(X(16), Y(16), 9 * u, 10.2f * u, bg);
        R(15, 10, 2.5f, 12, bg);
        R(10, 15, 12, 2.5f, bg);
        break;
    }
}

namespace {

const u32 kAccentExp = hex(0xA03A55);   // the app tile's wine red
constexpr float kListY = 38, kListH = 162, kRowH = 30;
constexpr float kAddX = 8, kAddY = 204, kAddW = 304, kAddH = 30;
// Month bar: L and R chips around the month, then the app menu.
constexpr float kPrevX = 44, kNextX = 210, kArrowY = 6, kArrowW = 34, kArrowH = 26;
constexpr float kMenuX = 250, kMenuW = 64;

std::string monthTitle(int y, int m)
{
    return std::string(rtc::monthName(m - 1)) + " " + std::to_string(y);
}

std::string dayTitle(int d, int today)
{
    if (d == today) return "Today";
    if (d == date::addDays(today, -1)) return "Yesterday";
    return date::formatShort(d);
}

// A ring segment from angle a0 to a1 (radians, clockwise from +x).
void arc(Gfx& g, float cx, float cy, float r0, float r1, float a0, float a1, u32 color)
{
    const int n = std::max(2, (int)((a1 - a0) / 0.1f) + 1);
    for (int i = 0; i < n; i++) {
        const float t0 = a0 + (a1 - a0) * i / n, t1 = a0 + (a1 - a0) * (i + 1) / n;
        const float c0 = std::cos(t0), s0 = std::sin(t0), c1 = std::cos(t1), s1 = std::sin(t1);
        g.tri(cx + c0 * r1, cy + s0 * r1, cx + c1 * r1, cy + s1 * r1, cx + c0 * r0, cy + s0 * r0, color);
        g.tri(cx + c0 * r0, cy + s0 * r0, cx + c1 * r1, cy + s1 * r1, cx + c1 * r0, cy + s1 * r0, color);
    }
}

// A big amount scaled down until it fits `maxW`.
void heroText(Gfx& g, const std::string& s, float x, float y, float maxScale, float maxW, u32 color, Align align)
{
    const float w = g.textWidth(s.c_str(), maxScale);
    const float scale = w > maxW ? maxScale * maxW / w : maxScale;
    g.text(s.c_str(), x, y + (g.lineHeight(maxScale) - g.lineHeight(scale)) * 0.5f, scale, color, align);
}

} // namespace

// ============================================================ ExpensesScene

namespace {
GateSpec expensesGate()
{
    GateSpec s;
    s.id = AppVault::Expenses;
    s.icon = IconId::Expenses;
    s.accent = kAccentExp;
    s.optional = true;
    s.plainFile = "expenses.json";
    s.dump = [] { return expenses::toText(); };
    s.writePlain = [](const std::string& text) { return expenses::writePlainFile(text); };
    s.onOpen = [] { expenses::unload(); };    // reads again from the protected file
    s.onClose = [] { expenses::unload(); };   // locked: nothing in memory
    return s;
}

AppVault& expVault() { return AppVault::get(AppVault::Expenses); }
bool expensesProtected() { return expVault().onCard() || expVault().isOpen(); }
} // namespace

ExpensesScene::ExpensesScene() : gate_(expensesGate())
{
    today_ = date::today();
    if (debugDemo() && !expenses::locked()) expenses::seedDemo(today_);
    list_.setBounds(6, kListY, 308, kListH);
    list_.setRowHeight(kRowH);
    list_.setSelectFirst(true);
    list_.setDpadOnly(true);   // the Circle Pad scrolls the entry's note on top
    const date::Ymd t = date::unpack(today_);
    year_ = t.y;
    month_ = t.m;
    refresh();
}

void ExpensesScene::showThisMonth()
{
    const date::Ymd t = date::unpack(date::today());
    setMonth(t.y, t.m);
}

void ExpensesScene::setMonth(int year, int month)
{
    year_ = year;
    month_ = month;
    rows_.clear();
    list_.setCount(0);
    list_.setSelected(0);
    refresh();
}

void ExpensesScene::stepMonth(int by)
{
    const date::Ymd m = date::unpack(date::addMonths(date::pack(year_, month_, 1), by));
    setMonth(m.y, m.m);
    sound::play(Sfx::Tap);
}

int ExpensesScene::selectedId() const
{
    if (rows_.empty()) return -1;
    const money::DayRow& r = rows_[std::min(list_.selected(), (int)rows_.size() - 1)];
    if (r.header || r.index < 0 || r.index >= (int)expenses::all().size()) return -1;
    return expenses::all()[r.index].id;
}

void ExpensesScene::select(int id)
{
    for (int i = 0; i < (int)rows_.size(); i++)
        if (!rows_[i].header && expenses::all()[rows_[i].index].id == id) { list_.setSelected(i); return; }
}

void ExpensesScene::refresh()
{
    today_ = date::today();
    const int keep = pendingSelect_ >= 0 ? pendingSelect_ : selectedId();
    if (pendingSelect_ >= 0) {   // just saved: show its month
        if (const Expense* e = expenses::find(pendingSelect_)) {
            const date::Ymd d = date::unpack(e->date);
            year_ = d.y;
            month_ = d.m;
        }
        pendingSelect_ = -1;
    }
    const int old = list_.selected();
    rows_ = money::groupByDay(expenses::all(), year_, month_);
    list_.setCount((int)rows_.size());
    if (keep >= 0) select(keep);
    if (selectedId() != keep || keep < 0) list_.setSelected(std::min(old, std::max(0, (int)rows_.size() - 1)));
    fixSelection(-1);
}

void ExpensesScene::fixSelection(int previous)
{
    const int n = (int)rows_.size();
    if (n == 0) return;
    int s = std::clamp(list_.selected(), 0, n - 1);
    if (!rows_[s].header) return;
    const int dir = (previous >= 0 && s < previous) ? -1 : 1;
    for (int i = s; i >= 0 && i < n; i += dir)
        if (!rows_[i].header) { list_.setSelected(i); return; }
    for (int i = s; i >= 0 && i < n; i -= dir)
        if (!rows_[i].header) { list_.setSelected(i); return; }
}

void ExpensesScene::startNew(App& app)
{
    if (!gate_.ready()) { pendingNew_ = true; return; }   // after unlocking
    newEntry(app);
}

void ExpensesScene::newEntry(App& app)
{
    Expense e;
    e.date = date::today();
    e.category = 0;
    // Start on the category of the last entry added: it's often the same again.
    int best = -1;
    for (const Expense& x : expenses::all())
        if (!x.income && x.id > best) { best = x.id; e.category = x.category; }
    sound::play(Sfx::Open);
    app.push(std::make_unique<ExpenseEditScene>(e, true, "New Expense", [this](App&, int id) { pendingSelect_ = id; }));
}

void ExpensesScene::entryMenu(App& app, int id)
{
    const Expense* e = expenses::find(id);
    if (!e) return;
    const std::string sym = expenses::currency();
    const std::string head = money::format(e->cents, sym, e->income) + "  ·  " +
                             (e->income ? std::string("Income") : expenses::categoryName(e->category));
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>(head, std::vector<std::string>{"Edit", "Duplicate (today)", "!Delete"},
        [this, id, head](App& a, int choice) {
            const Expense* x = expenses::find(id);
            if (!x || choice < 0) return;
            if (choice == 0) {
                a.push(std::make_unique<ExpenseEditScene>(*x, false, "Edit Entry", [this](App&, int sid) { pendingSelect_ = sid; }));
            } else if (choice == 1) {
                Expense copy = *x;
                copy.id = 0;
                copy.date = date::today();
                a.push(std::make_unique<ExpenseEditScene>(copy, true, "Duplicate", [this](App&, int sid) { pendingSelect_ = sid; }));
            } else {
                const std::string what = head + (x->note.empty() ? "" : "  ·  " + x->note);
                a.push(std::make_unique<DialogScene>("Delete entry?", what + " will be removed.", "Delete", "Cancel",
                    [this, id](App&, bool ok) {
                        if (!ok) return;
                        expenses::remove(id);
                        expenses::save();
                        refresh();
                    }, true));
            }
        }));
}

void ExpensesScene::appMenu(App& app)
{
    const std::string sym = expenses::currency();
    const long long budget = expenses::budget();
    enum { Budget, Currency, Rename, Export, ThisMonth, Protect, ChangePw, Unprotect, LockNow };
    std::vector<std::string> labels;
    std::vector<int> actions;
    auto add = [&](const std::string& s, int a) { labels.push_back(s); actions.push_back(a); };
    add(budget > 0 ? "Monthly budget: " + money::format(budget, sym) : "Set a monthly budget", Budget);
    add("Currency symbol: " + sym, Currency);
    add("Rename categories", Rename);
    add("Export " + monthTitle(year_, month_) + " as CSV", Export);
    const date::Ymd t = date::unpack(date::today());
    if (t.y != year_ || t.m != month_) add("Go to this month", ThisMonth);
    if (gate_.isProtected()) {
        add("Change the Expenses password", ChangePw);
        add("!Remove password protection", Unprotect);
        add("Lock now", LockNow);
    } else {
        add("Protect with a password", Protect);
    }
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>("Expenses", labels, [this, actions](App& a, int choice) {
        if (choice < 0 || choice >= (int)actions.size()) return;
        switch (actions[choice]) {
        case Budget:
            a.push(std::make_unique<AmountEntryScene>("Monthly budget",
                "Each month's spending is measured against it, with what's left per day. None turns it off.",
                expenses::budget(), expenses::currency(), true, kAccentExp, [](App& b, bool saved, long long cents) {
                    if (!saved) return;
                    expenses::budget() = cents;
                    expenses::save();
                    b.toast(cents > 0 ? "Budget saved" : "No monthly budget");
                }));
            break;
        case Currency: currencyMenu(a); break;
        case Rename: renameMenu(a); break;
        case Export: exportMonth(a); break;
        case Protect: gate_.protect(a); break;
        case ChangePw: gate_.changePassword(a); break;
        case Unprotect: gate_.unprotect(a); break;
        case LockNow: expVault().close(); break;
        default: showThisMonth(); break;
        }
    }));
}

void ExpensesScene::currencyMenu(App& app)
{
    static const char* const kSymbols[] = {"$", "\u20AC", "\u00A3", "\u00A5", "kr", "CHF"};
    constexpr int n = sizeof kSymbols / sizeof kSymbols[0];
    std::vector<std::string> labels(kSymbols, kSymbols + n);
    int current = -1;
    for (int i = 0; i < n; i++) if (expenses::currency() == kSymbols[i]) current = i;
    labels.push_back(current < 0 ? "Other: " + expenses::currency() : "Other...");
    if (current < 0) current = n;
    app.push(std::make_unique<ActionSheetScene>("Currency symbol", labels, current, [](App& a, int pick) {
        if (pick < 0) return;
        if (pick < n) {
            expenses::currency() = kSymbols[pick];
            expenses::save();
            return;
        }
        a.push(std::make_unique<TextEditScene>("Currency symbol", expenses::currency(), TextEditScene::SingleLine, 4,
            [](App&, bool saved, const std::string& text) {
                if (!saved || text.empty()) return;
                expenses::currency() = text;
                expenses::save();
            }));
    }));
}

void ExpensesScene::renameMenu(App& app)
{
    app.push(std::make_unique<ActionSheetScene>("Rename a category", expenses::categoryNames(), [](App& a, int pick) {
        if (pick < 0) return;
        a.push(std::make_unique<TextEditScene>("Category name (empty: " + std::string(expenses::defaultCategoryName(pick)) + ")",
            expenses::categoryName(pick), TextEditScene::SingleLine, 16,
            [pick](App&, bool saved, const std::string& text) {
                if (!saved) return;
                expenses::setCategoryName(pick, text);
                expenses::save();
            }));
    }));
}

void ExpensesScene::exportMonth(App& app)
{
    const int y = year_, m = month_;
    if (money::totalsFor(expenses::all(), y, m).entries == 0) {
        sound::play(Sfx::Error);
        app.toast(("Nothing to export for " + monthTitle(y, m)).c_str());
        return;
    }
    char file[48];
    snprintf(file, sizeof file, "exports/expenses-%04d-%02d.csv", y, m);
    app.push(std::make_unique<DialogScene>("Export " + monthTitle(y, m) + "?",
        std::string("Saves ") + file + " in the Folio folder for a spreadsheet. The CSV file is NOT encrypted, "
        "even when encryption is on.", "Export", "Cancel", [y, m](App& a, bool ok) {
            if (!ok) return;
            std::string name;
            int count = 0;
            const bool done = expenses::exportCsv(y, m, name, &count);
            char msg[96];
            if (done) snprintf(msg, sizeof msg, "Exported %d %s to %s", count, count == 1 ? "entry" : "entries", name.c_str());
            else snprintf(msg, sizeof msg, "Export failed");
            sound::play(done ? Sfx::Success : Sfx::Error);
            a.toast(msg);
        }));
}

void ExpensesScene::update(App& app, const Input& in, float dt)
{
    const bool ready = gate_.update(app, in);
    if (ready != wasReady_) { wasReady_ = ready; refresh(); }
    if (!ready) return;
    if (pendingNew_) { pendingNew_ = false; newEntry(app); return; }
    const bool backTap = back_.update(in);
    if (date::today() != today_) refresh();   // midnight with the app open

    const int before = list_.selected();
    const int picked = list_.update(in, dt);
    fixSelection(before);
    detail_.follow(selectedId());
    detail_.update(dt);
    if (picked >= 0 && picked < (int)rows_.size() && !rows_[picked].header) {
        const Expense& e = expenses::all()[rows_[picked].index];
        sound::play(Sfx::Open);
        app.push(std::make_unique<ExpenseEditScene>(e, false, "Edit Entry", [this](App&, int id) { pendingSelect_ = id; }));
        return;
    }
    const int lp = list_.longPressed();
    if (lp >= 0 && lp < (int)rows_.size() && !rows_[lp].header) {
        in.consumeLongPress();
        entryMenu(app, expenses::all()[rows_[lp].index].id);
        return;
    }
    if (in.pressed(KEY_Y) && selectedId() >= 0) {
        entryMenu(app, selectedId());
        return;
    }

    held_ = -1;
    if (in.holdingIn(kPrevX, kArrowY, kArrowW, kArrowH)) held_ = 0;
    if (in.holdingIn(kNextX, kArrowY, kArrowW, kArrowH)) held_ = 1;
    if (in.holdingIn(kMenuX, kArrowY, kMenuW, kArrowH)) held_ = 2;
    if (in.holdingIn(kAddX, kAddY, kAddW, kAddH)) held_ = 3;
    if (in.repeated(KEY_L) || in.tappedIn(kPrevX, kArrowY, kArrowW, kArrowH)) stepMonth(-1);
    if (in.repeated(KEY_R) || in.tappedIn(kNextX, kArrowY, kArrowW, kArrowH)) stepMonth(1);
    if (in.pressed(KEY_SELECT) || in.tappedIn(kMenuX, kArrowY, kMenuW, kArrowH)) {
        appMenu(app);
    } else if (in.pressed(KEY_X) || in.tappedIn(kAddX, kAddY, kAddW, kAddH)) {
        newEntry(app);
    } else if (in.pressed(KEY_B) || backTap) {
        sound::play(Sfx::Close);
        app.pop();
    }
}

void ExpensesScene::drawTop(Gfx& g)
{
    if (!gate_.ready()) { gate_.drawLockedTop(g); return; }
    const std::string sym = expenses::currency();
    const auto& all = expenses::all();
    const money::MonthTotals t = money::totalsFor(all, year_, month_);
    const long long budget = expenses::budget();
    const money::BudgetStatus b = money::budgetStatus(budget, t.spent, year_, month_, today_);
    char buf[96];

    // ---- this month: spent, budget, what's left
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 26, 372, 124);
    g.setDepth(depth::kContent);
    g.rect(14, 38, 4, 100, kAccentExp);
    const bool thisMonth = today_ / 100 == year_ * 100 + month_;
    snprintf(buf, sizeof buf, "Spent in %s%s", rtc::monthName(month_ - 1),
             thisMonth ? "" : (" " + std::to_string(year_)).c_str());
    g.textFit(buf, 28, 32, 176, 0.45f, kInkSoft);
    const bool over = b.hasBudget && b.left < 0;
    g.setDepth(depth::kHero);
    heroText(g, money::format(t.spent, sym), 28, 46, 1.25f, 176, over ? kDanger : kInk, Align::Left);
    g.setDepth(depth::kContent);
    if (b.hasBudget) {
        const float frac = std::min(1.0f, (float)t.spent / (float)budget);
        const u32 bar = over ? kDanger : (b.percentUsed >= 90 ? hex(0xF0A030) : kGood);
        g.roundRect(28, 92, 172, 8, 4, inkA(0x18));
        if (frac > 0) g.roundRect(28, 92, std::max(8.0f, 172 * frac), 8, 4, bar);
        snprintf(buf, sizeof buf, "%d%% of %s", b.percentUsed, money::format(budget, sym).c_str());
        g.textFit(buf, 28, 104, 176, 0.4f, kInkSoft);
        std::string line;
        u32 color = kInk;
        if (over) {
            line = "Over budget by " + money::format(-b.left, sym);
            color = kDanger;
        } else if (thisMonth) {
            line = money::format(b.perDay, sym) + " a day for " + std::to_string(b.daysLeft) +
                   (b.daysLeft == 1 ? " day" : " days");
        } else if (b.daysLeft > 0) {
            line = money::format(b.perDay, sym) + " a day";
        } else {
            line = money::format(b.left, sym) + " under budget";
            color = kGood;
        }
        g.textFit(line.c_str(), 28, 118, 176, 0.46f, color);
    } else {
        g.text("No monthly budget", 28, 96, 0.45f, kInkSoft);
        drawPrompt(g, 28, 114, "SELECT", "Menu to set one", kInkSoft, 0.4f);
    }
    if (t.income > 0) {
        const std::string inc = "Income " + money::format(t.income, sym, true);
        g.textFit(inc.c_str(), 28, 134, 176, 0.4f, expenseIncomeColor());
    }

    // ---- where it went: donut and legend
    const float cx = 250, cy = 88, r1 = 40, r0 = 25;
    const float kPi = 3.14159265f;
    int order[kExpenseCategories];
    int shown = 0;
    for (int c = 0; c < kExpenseCategories; c++) {   // biggest first (insertion sort: 7 at most)
        if (t.byCategory[c] <= 0) continue;
        int i = shown++;
        for (; i > 0 && t.byCategory[order[i - 1]] < t.byCategory[c]; i--) order[i] = order[i - 1];
        order[i] = c;
    }
    if (t.spent <= 0) {
        g.ring(cx, cy, r0, r1, inkA(0x14), 48);
        g.text("Nothing", cx, cy - 13, 0.38f, kInkSoft, Align::Center);
        g.text("spent yet", cx, cy + 1, 0.38f, kInkSoft, Align::Center);
    } else {
        const int sel = selectedId();
        const Expense* se = sel >= 0 ? expenses::find(sel) : nullptr;
        float a = -kPi / 2;
        const float gap = shown > 1 ? 0.025f : 0.0f;
        for (int i = 0; i < shown; i++) {
            const int c = order[i];
            const float sweep = 2 * kPi * (float)((double)t.byCategory[c] / (double)t.spent);
            const bool lit = se && !se->income && se->category == c;   // the selected entry's slice stands out
            g.setDepth(lit ? depth::kHero : depth::kContent);
            arc(g, cx, cy, r0 - (lit ? 2 : 0), r1 + (lit ? 3 : 0), a + gap, a + sweep - gap, expenseCategoryColor(c));
            a += sweep;
        }
        g.setDepth(depth::kContent);
        if (b.hasBudget) {
            snprintf(buf, sizeof buf, "%d%%", b.percentUsed);
            g.text(buf, cx, cy - 13, 0.55f, over ? kDanger : kInk, Align::Center);
            g.text("of budget", cx, cy + 4, 0.32f, kInkSoft, Align::Center);
        } else {
            snprintf(buf, sizeof buf, "%d", t.entries);
            g.text(buf, cx, cy - 13, 0.55f, kInk, Align::Center);
            g.text(t.entries == 1 ? "entry" : "entries", cx, cy + 4, 0.32f, kInkSoft, Align::Center);
        }
    }
    const float ly = cy - shown * 7.5f;
    for (int i = 0; i < shown; i++) {
        const int c = order[i];
        const float y = ly + i * 15;
        g.circle(302, y + 7, 4, expenseCategoryColor(c));
        const int pct = (int)(t.byCategory[c] * 100 / t.spent);
        snprintf(buf, sizeof buf, "%d%%", pct);
        g.text(buf, 380, y, 0.36f, kInkSoft, Align::Right);
        g.textFit(expenses::categoryName(c).c_str(), 309, y, 48, 0.36f, kInk);
    }

    // ---- the last six months
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 156, 190, 78);
    g.setDepth(depth::kContent);
    const std::vector<long long> six = money::spentByMonth(all, year_, month_, 6);
    long long top = std::max(budget, 1LL), sum = 0;
    for (long long v : six) { top = std::max(top, v); sum += v; }
    g.text("6 months", 24, 160, 0.38f, kInkSoft);
    const std::string avg = "avg " + money::formatWhole(sum / 6, sym);
    g.textFit(avg.c_str(), 196, 160, 100, 0.38f, kInkSoft, Align::Right);
    const float base = 216, maxH = 36;
    for (int i = 0; i < 6; i++) {
        const float x = 26 + i * 29;
        const float h = six[i] > 0 ? std::max(2.0f, maxH * (float)((double)six[i] / (double)top)) : 0;
        const bool cur = i == 5;
        const u32 c = budget > 0 && six[i] > budget ? kDanger : kAccentExp;
        g.roundRect(x, base - maxH, 20, maxH, 3, inkA(0x0A));
        if (h > 0) {
            g.setDepth(cur ? depth::kHero : depth::kContent);
            g.roundRect(x, base - h, 20, h, 3, cur ? c : fade(c, 0.45f));
            g.setDepth(depth::kContent);
        }
        const int mm = ((month_ - 1 - (5 - i)) % 12 + 12) % 12 + 1;
        g.text(date::monthShort(mm), x + 10, base + 1, 0.32f, cur ? kInk : kInkSoft, Align::Center);
    }
    if (budget > 0) {   // the budget as a dashed line
        const float y = base - maxH * (float)((double)budget / (double)top);
        for (float x = 22; x < 196; x += 8) g.rect(x, y, 4, 1, fade(kDanger, 0.7f));
    }

    // ---- the selected entry
    g.setDepth(depth::kPanel);
    drawPanel(g, 210, 156, 176, 78);
    g.setDepth(depth::kContent);
    const int id = selectedId();
    const Expense* e = id >= 0 ? expenses::find(id) : nullptr;
    if (!e) {
        drawPrompt(g, 222, 162, "\uE002", "Add an expense", kInkSoft, 0.42f);
        float x = 222;
        x += drawPrompt(g, x, 182, "\uE004", "", kInkSoft, 0.42f);
        drawPrompt(g, x, 182, "\uE005", "Month", kInkSoft, 0.42f);
        drawPrompt(g, 222, 202, "SELECT", "Menu", kInkSoft, 0.42f);
        return;
    }
    const u32 color = e->income ? expenseIncomeColor() : expenseCategoryColor(e->category);
    g.circle(232, 178, 14, color);
    drawExpenseGlyph(g, e->income ? -1 : e->category, 232, 178, 20, kWhite, color);
    const std::string what = (e->income ? std::string("Income") : expenses::categoryName(e->category)) + "  ·  " +
                             dayTitle(e->date, today_);
    g.textFit(what.c_str(), 252, 161, 128, 0.38f, kInkSoft);
    g.setDepth(depth::kHero);
    heroText(g, money::format(e->cents, sym, e->income), 252, 174, 0.66f, 128, e->income ? expenseIncomeColor() : kInk,
             Align::Left);
    g.setDepth(depth::kContent);
    float y = detail_.begin(g, 220, 197, 160, 33);
    if (e->note.empty()) {
        drawPrompt(g, 220, y + 2, "\uE003", "Edit, duplicate, delete", kInkSoft, 0.38f);
        y += 16;
    } else {
        y = detail_.text(g, e->note, 220, y, 158, 0.42f, kInk);
    }
    detail_.end(g, y);
}

void ExpensesScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    if (!gate_.ready()) { gate_.drawLockedBottom(g); return; }
    drawChip(g, kPrevX, kArrowY, kArrowW, kArrowH, "<", false, held_ == 0, kAccentExp);
    drawChip(g, kNextX, kArrowY, kArrowW, kArrowH, ">", false, held_ == 1, kAccentExp);
    const std::string m = std::string(date::monthShort(month_)) + " " + std::to_string(year_);
    g.text(m.c_str(), (kPrevX + kArrowW + kNextX) * 0.5f, kArrowY + (kArrowH - g.lineHeight(0.55f)) * 0.5f, 0.55f, kInk,
           Align::Center);
    drawChip(g, kMenuX, kArrowY, kMenuW, kArrowH, "Menu", false, held_ == 2, kAccentExp);

    const std::string sym = expenses::currency();
    if (rows_.empty()) {
        drawEmptyState(g, 160, kListY + kListH * 0.5f, "No entries this month", "Tap + Add expense, or press \uE002");
    } else {
        const auto& all = expenses::all();
        const int pressed = list_.pressedRow();
        list_.draw(g, [&](Gfx& g, int i, float x, float y, float w, float h, bool sel) {
            const money::DayRow& r = rows_[i];
            if (r.header) {
                const float ty = y + h - 4 - g.lineHeight(0.42f);
                g.text(dayTitle(r.date, today_).c_str(), x + 6, ty, 0.42f, kInkSoft);
                float rx = x + w - 14;
                if (r.spent > 0) rx -= g.text(money::format(r.spent, sym).c_str(), rx, ty, 0.42f, kInkSoft, Align::Right) + 8;
                if (r.income > 0) g.text(money::format(r.income, sym, true).c_str(), rx, ty, 0.42f, expenseIncomeColor(), Align::Right);
                g.rect(x + 6, y + h - 2, w - 20, 1, inkA(0x18));
                return;
            }
            const Expense& e = all[r.index];
            const u32 color = e.income ? expenseIncomeColor() : expenseCategoryColor(e.category);
            g.roundRect(x + 2, y + 1, w - 10, h - 2, 8,
                        sel ? ui(hex(0xFFFFFF, 0xF0)) : (i == pressed ? ui(hex(0xFFFFFF, 0xC0)) : ui(hex(0xFFFFFF, 0x80))));
            g.circle(x + 18, y + h * 0.5f, 10, color);
            drawExpenseGlyph(g, e.income ? -1 : e.category, x + 18, y + h * 0.5f, 14, kWhite, color);
            const std::string amount = money::format(e.cents, sym, e.income);
            const float aw = g.text(amount.c_str(), x + w - 16, y + (h - g.lineHeight(0.5f)) * 0.5f, 0.5f,
                                    e.income ? expenseIncomeColor() : kInk, Align::Right);
            const std::string cat = e.income ? std::string("Income") : expenses::categoryName(e.category);
            const float tw = w - 16 - aw - 8 - 34;
            g.clip(x + 32, y, tw, h);
            if (e.note.empty()) {
                g.textFit(cat.c_str(), x + 34, y + (h - g.lineHeight(0.48f)) * 0.5f, tw - 2, 0.48f, kInk);
            } else {
                g.textFit(e.note.c_str(), x + 34, y + 1, tw - 2, 0.46f, kInk);
                g.textFit(cat.c_str(), x + 34, y + 16, tw - 2, 0.34f, kInkSoft);
            }
            g.unclip();
        });
    }
    drawButton(g, kAddX, kAddY, kAddW, kAddH, "+  Add expense", held_ == 3, kAccentExp);
}

// ========================================================= ExpenseEditScene

namespace {
constexpr float kTypeX = 44, kTypeY = 6, kTypeW = 130, kTypeH = 26;
constexpr float kDateX = 180, kDateW = 134;
constexpr float kCatY = 38, kCatH = 32, kCatX = 8, kCatStep = 44, kCatW = 40;
constexpr float kNoteX = 8, kNoteY = 76, kNoteW = 304, kNoteH = 30;
constexpr float kPadY = 112, kKeyW = 64, kKeyH = 28, kGap = 3;
constexpr float kSideX = 212, kSideW = 102;
constexpr float kSaveY = kPadY, kSaveH = 3 * kKeyH + 2 * kGap;
constexpr float kStickY = kPadY + 3 * (kKeyH + kGap);
const char* const kTypes[] = {"Expense", "Income"};
} // namespace

ExpenseEditScene::ExpenseEditScene(const Expense& draft, bool isNew, const char* title, Callback onSaved)
    : e_(draft), isNew_(isNew), title_(title), onSaved_(std::move(onSaved))
{
    pad_.setLayout(8, kPadY, kKeyW, kKeyH, kGap);
    pad_.setStickChip(kSideX, kStickY, kSideW, kKeyH);
    pad_.value().setCents(e_.cents);
    if (!e_.date) e_.date = date::today();
}

void ExpenseEditScene::setCategory(int c)
{
    e_.category = (c % kExpenseCategories + kExpenseCategories) % kExpenseCategories;
    sound::play(Sfx::Toggle);
}

void ExpenseEditScene::editNote(App& app)
{
    sound::play(Sfx::Open);
    auto editor = std::make_unique<TextEditScene>("Note", e_.note, TextEditScene::SingleLine, 80,
        [this](App&, bool saved, const std::string& text) { if (saved) e_.note = text; });
    if (expensesProtected()) {   // nothing learned; closes if Expenses locks itself
        editor->setPrivacy(TextEditScene::Private);
        editor->setGuard([](const Input& in) { return expVault().keepAlive(in.down || in.touching || in.held); });
    }
    app.push(std::move(editor));
}

void ExpenseEditScene::pickDate(App& app)
{
    sound::play(Sfx::Open);
    app.push(std::make_unique<DatePickerScene>(e_.income ? "Date received" : "Date spent", e_.date, false,
        [this](App&, int d) { if (d > 0) e_.date = d; }));
}

void ExpenseEditScene::save(App& app)
{
    if (closed_) return;
    const long long cents = pad_.value().cents();
    if (cents <= 0) {
        sound::play(Sfx::Error);
        app.toast("Type an amount first");
        return;
    }
    e_.cents = cents;
    if (isNew_) {
        e_.id = expenses::newId();
        expenses::all().push_back(e_);
    } else if (Expense* x = expenses::find(e_.id)) {
        *x = e_;
    } else {
        expenses::all().push_back(e_);   // deleted meanwhile: keep what was typed
    }
    expenses::save();
    closed_ = true;
    sound::play(Sfx::Success);
    if (onSaved_) onSaved_(app, e_.id);
    app.pop();
}

void ExpenseEditScene::update(App& app, const Input& input, float)
{
    if (closed_) return;
    // Protected and locked meanwhile (idle, sleep): leave without showing or saving.
    if (expensesProtected() && !expVault().keepAlive(input.down || input.touching || input.held)) {
        closed_ = true;
        app.pop();
        return;
    }
    Input in = input;
    if (pad_.updateStick(app, in)) { save(app); return; }
    const bool backTap = back_.update(in);
    pad_.update(in);

    held_ = -1;
    if (in.holdingIn(kDateX, kTypeY, kDateW, kTypeH)) held_ = 0;
    if (in.holdingIn(kNoteX, kNoteY, kNoteW, kNoteH)) held_ = 1;
    if (in.holdingIn(kSideX, kSaveY, kSideW, kSaveH)) held_ = 2;
    for (int c = 0; c < kExpenseCategories && !e_.income; c++)
        if (in.holdingIn(kCatX + c * kCatStep, kCatY, kCatW, kCatH)) held_ = 10 + c;

    const int type = segmentedHit(in, kTypeX, kTypeY, kTypeW, kTypeH, 2);
    if (type >= 0 && (type == 1) != e_.income) {
        e_.income = type == 1;
        sound::play(Sfx::Toggle);
    }
    if (!e_.income) {
        for (int c = 0; c < kExpenseCategories; c++)
            if (in.tappedIn(kCatX + c * kCatStep, kCatY, kCatW, kCatH)) setCategory(c);
        if (in.repeated(KEY_L)) setCategory(e_.category - 1);
        if (in.repeated(KEY_R)) setCategory(e_.category + 1);
    }
    if (in.tappedIn(kDateX, kTypeY, kDateW, kTypeH)) { pickDate(app); return; }
    if (in.pressed(KEY_X) || in.tappedIn(kNoteX, kNoteY, kNoteW, kNoteH)) { editNote(app); return; }
    if (in.pressed(KEY_A) || in.tappedIn(kSideX, kSaveY, kSideW, kSaveH)) { save(app); return; }
    if (in.pressed(KEY_B) || backTap) {
        closed_ = true;
        sound::play(Sfx::Close);
        app.pop();
    }
}

void ExpenseEditScene::drawTop(Gfx& g)
{
    const std::string sym = expenses::currency();
    const u32 color = e_.income ? expenseIncomeColor() : expenseCategoryColor(e_.category);
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 28, 372, 204);
    g.setDepth(depth::kContent);
    g.rect(14, 40, 4, 180, color);

    g.circle(66, 84, 30, color);
    drawExpenseGlyph(g, e_.income ? -1 : e_.category, 66, 84, 38, kWhite, color);
    const std::string kind = e_.income ? std::string("Income") : expenses::categoryName(e_.category);
    g.textFit(kind.c_str(), 110, 44, 260, 0.5f, kInkSoft);
    std::string amount = pad_.value().display(sym);
    if (e_.income) amount = "+" + amount;
    g.setDepth(depth::kHero);
    heroText(g, amount, 110, 62, 1.4f, 262, pad_.value().cents() ? (e_.income ? expenseIncomeColor() : kInk) : kInkSoft,
             Align::Left);
    g.setDepth(depth::kContent);

    const std::string when = date::formatLong(e_.date) + "  ·  " + date::relative(e_.date);
    g.textFit(when.c_str(), 30, 124, 346, 0.45f, kInk);
    g.textFit(e_.note.empty() ? "No note" : e_.note.c_str(), 30, 142, 346, 0.45f, e_.note.empty() ? kInkSoft : kInk);
    g.rect(30, 162, 340, 1, inkA(0x14));

    if (pad_.stickOn()) {
        pad_.drawStickHelp(g, 120, 168, "Save");
        return;
    }
    const float c1 = 34, c2 = 150, c3 = 266;
    drawPrompt(g, c1, 172, "\uE000", "Save", kInkSoft, 0.42f);
    drawPrompt(g, c2, 172, "\uE001", "Cancel", kInkSoft, 0.42f);
    drawPrompt(g, c3, 172, "\uE002", "Note", kInkSoft, 0.42f);
    drawPrompt(g, c1, 192, "\uE003", "Delete digit", kInkSoft, 0.42f);
    if (!e_.income) {
        const float w = drawPrompt(g, c2, 192, "\uE004", "", kInkSoft, 0.42f);
        drawPrompt(g, c2 + w, 192, "\uE005", "Category", kInkSoft, 0.42f);
    }
    drawPrompt(g, c3, 192, "SELECT", "Stick", kInkSoft, 0.42f);
    drawPrompt(g, c1, 212, "\uE006", "Highlight a key or field", kInkSoft, 0.42f);
}

void ExpenseEditScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    const u32 accent = e_.income ? expenseIncomeColor() : kAccentExp;
    drawSegmented(g, kTypeX, kTypeY, kTypeW, kTypeH, kTypes, 2, e_.income ? 1 : 0, accent);
    const std::string d = e_.date == date::today() ? "Today" : date::formatShort(e_.date);
    drawChip(g, kDateX, kTypeY, kDateW, kTypeH, d.c_str(), false, held_ == 0, accent);

    if (e_.income) {
        g.text("Money in: shown as income,", 160, kCatY + 1, 0.42f, kInkSoft, Align::Center);
        g.text("not counted as spending", 160, kCatY + 16, 0.42f, kInkSoft, Align::Center);
    } else {
        for (int c = 0; c < kExpenseCategories; c++) {
            const float x = kCatX + c * kCatStep;
            const u32 cc = expenseCategoryColor(c);
            const bool on = e_.category == c;
            focus::add(x, kCatY, kCatW, kCatH);
            u32 bg;
            if (on) {
                g.roundRectV(x, kCatY, kCatW, kCatH, 10, lerp(cc, kWhite, 0.2f), cc);
                bg = cc;
            } else {
                bg = held_ == 10 + c ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xE8));
                g.roundRect(x, kCatY + 1, kCatW, kCatH, 10, kShadow);
                g.roundRect(x, kCatY, kCatW, kCatH, 10, bg);
            }
            drawExpenseGlyph(g, c, x + kCatW * 0.5f, kCatY + kCatH * 0.5f, 22, on ? kWhite : cc, bg);
        }
    }

    focus::add(kNoteX, kNoteY, kNoteW, kNoteH);
    g.roundRect(kNoteX, kNoteY, kNoteW, kNoteH, 10, held_ == 1 ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xE8)));
    if (e_.note.empty()) {
        drawPrompt(g, kNoteX + 10, kNoteY + 7, "\uE002", e_.income ? "Add a note (optional)" : "Add a note: what was it?",
                   fade(kInkSoft, 0.8f), 0.44f);
    } else {
        g.textFit(e_.note.c_str(), kNoteX + 10, kNoteY + (kNoteH - g.lineHeight(0.48f)) * 0.5f, kNoteW - 20, 0.48f, kInk);
    }

    pad_.draw(g, accent);
    const std::string amount = pad_.value().display(expenses::currency());
    const bool held = held_ == 2;
    // Save shows the amount, so the touch screen alone tells what will be saved.
    drawButton(g, kSideX, kSaveY, kSideW, kSaveH, "", held, accent);
    const float lift = held ? 0.0f : 2.0f;
    g.text("Save", kSideX + kSideW * 0.5f, kSaveY + 22 - lift, 0.6f, kWhite, Align::Center);
    g.textFit(amount.c_str(), kSideX + kSideW * 0.5f, kSaveY + 48 - lift, kSideW - 10, 0.45f, kWhite, Align::Center);
}
