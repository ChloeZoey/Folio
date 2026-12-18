#pragma once
// Journal: one entry per day, with a mood. Two tabs on the touch screen (L/R):
// Entries (newest first; today's "How was your day?" leads the list until
// it's written) and Month (a calendar coloured by mood). The top screen shows
// the selected day: its entry (the Circle Pad scrolls it), word count, the
// writing streak and "On this day" (entries from the same date in earlier
// months and years). A or double tap writes/edits the day, X writes today,
// Y (or hold) opens the entry's menu: Edit, Change mood, Delete.

#include <cstdint>
#include <functional>
#include <vector>

#include "apps/VaultUi.hpp"
#include "core/Scene.hpp"
#include "ui/ListView.hpp"
#include "ui/TopScroll.hpp"
#include "ui/Widgets.hpp"

class JournalScene : public Scene {
public:
    // showDate: select that day's entry on opening (from Find); 0 = today.
    explicit JournalScene(int showDate = 0);
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Journal"; }
    void onResume(App& app) override { (void)app; refresh(); }

    void writeToday(App& app);   // X, and the launcher quick action (after unlocking, if protected)

private:
    enum Tab { Entries, Month };

    void refresh();                    // rebuilds the list rows
    void select(int date);             // in both tabs
    int focusDate() const;             // the day the top screen shows
    void setTab(int tab);
    void write(App& app, int date);    // opens the editor (new or existing)
    void menu(App& app, int date);
    void pickMood(App& app, int date);
    void updateMonth(App& app, const Input& in);
    void appMenu(App& app);            // SELECT: password protection

    VaultGate gate_;                   // optional password (core/AppVault)
    bool wasReady_ = false;
    bool pendingWrite_ = false;

    int tab_ = Entries;
    std::vector<int> rows_;   // Entries tab: dates, today first even when unwritten
    ListView list_;
    int selDate_;             // Month tab: selected day
    int today_;
    TopScroll body_;
    int held_ = -1;
    BackButton back_;   // touch twin of B
};

// Five faces in a row, "No mood" and Cancel. Callback: 0-5, or -1 if cancelled.
class JournalMoodScene : public Scene {
public:
    using Callback = std::function<void(App& app, int mood)>;
    JournalMoodScene(int date, int current, Callback onPick);
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx&) override {}
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Mood"; }
    bool isOverlay() const override { return true; }
    bool usesFocus() const override { return true; }

private:
    void close(App& app, int mood);
    int date_, current_;
    Callback onPick_;
    bool closed_ = false;
    int held_ = -1;
};

// Mood colours and names (0 = none), and a face drawn for a mood.
uint32_t journalMoodColor(int mood);
const char* journalMoodName(int mood);
void drawJournalMood(Gfx& g, float cx, float cy, float r, int mood, uint32_t bg);
