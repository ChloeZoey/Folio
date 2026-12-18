#pragma once
// Expenses: a month at a glance. The touch screen lists the month's entries
// grouped by day (with each day's total); the top screen shows what was spent
// against the monthly budget, what's left per day, a category donut, the last
// six months and the selected entry. L/R change the month, X adds an entry,
// Y (or a hold) opens the entry's menu, SELECT the app's menu (budget,
// currency, category names, CSV export).

#include <cstdint>
#include <functional>
#include <vector>

#include "apps/AmountPad.hpp"
#include "apps/ExpenseMath.hpp"
#include "apps/VaultUi.hpp"
#include "core/Scene.hpp"
#include "ui/ListView.hpp"
#include "ui/TopScroll.hpp"
#include "ui/Widgets.hpp"

uint32_t expenseCategoryColor(int category);
uint32_t expenseIncomeColor();
// A category's glyph (or the income coin for category < 0), on the icons'
// 32-unit grid scaled to `size`; bg is the surface for cut-outs.
void drawExpenseGlyph(Gfx& g, int category, float cx, float cy, float size, uint32_t fg, uint32_t bg);

class ExpensesScene : public Scene {
public:
    ExpensesScene();
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Expenses"; }
    void onResume(App& app) override { (void)app; refresh(); }

    void startNew(App& app);                     // launcher quick action (after unlocking, if protected)
    void showThisMonth();                        // launcher quick action

private:
    void refresh();                    // rebuilds the rows, keeping the selection
    void setMonth(int year, int month);
    void stepMonth(int by);
    void newEntry(App& app);
    void entryMenu(App& app, int id);  // Y or long press
    void appMenu(App& app);            // SELECT or the Menu chip
    void currencyMenu(App& app);
    void renameMenu(App& app);
    void exportMonth(App& app);
    void fixSelection(int previous);   // keeps it off the day headers
    int selectedId() const;            // entry id, or -1
    void select(int id);

    int year_ = 0, month_ = 0;         // the month shown
    int today_ = 0;
    std::vector<money::DayRow> rows_;
    ListView list_;
    TopScroll detail_;                 // the selected entry's note
    int pendingSelect_ = -1;           // an entry just saved: show it
    VaultGate gate_;                   // optional password (core/AppVault)
    bool wasReady_ = false;
    bool pendingNew_ = false;
    int held_ = -1;
    BackButton back_;   // touch twin of B
};

class ExpenseEditScene : public Scene {
public:
    using Callback = std::function<void(App& app, int savedId)>;
    // A new entry (isNew) gets its id when saved; cancelling discards it.
    ExpenseEditScene(const Expense& draft, bool isNew, const char* title, Callback onSaved);
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return title_; }
    bool usesFocus() const override { return !pad_.stickOn(); }

private:
    void save(App& app);
    void editNote(App& app);
    void pickDate(App& app);
    void setCategory(int c);

    Expense e_;
    bool isNew_;
    const char* title_;
    Callback onSaved_;
    AmountPad pad_;
    int held_ = -1;
    bool closed_ = false;
    BackButton back_;   // cancel
};
