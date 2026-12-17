#pragma once
// Countdowns: days until (or since) the things that matter. The list is on
// the touch screen, upcoming soonest first, then past ones most recent first;
// the selected one is a big stereoscopic card on top. Yearly countdowns
// (birthdays, anniversaries) roll over to next year once the day has passed.

#include <cstdint>
#include <vector>

#include "core/Scene.hpp"
#include "ui/ListView.hpp"
#include "ui/Widgets.hpp"

uint32_t countdownColor(int index);
constexpr int kCountdownColors = 8;

class CountdownsScene : public Scene {
public:
    CountdownsScene();
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Countdowns"; }
    void onResume(App& app) override { (void)app; refresh(); }
    void startNew(App& app) { newCountdown(app); }   // launcher quick action

private:
    void refresh();                    // re-sorts, keeping the selection
    void newCountdown(App& app);
    void menu(App& app, int id);       // Y or long press
    int selectedId() const;

    std::vector<int> rows_;            // countdown ids in display order
    int upcoming_ = 0;                 // rows_[0..upcoming_) are still ahead
    ListView list_;
    long long stamp_ = -1;             // the minute the order was worked out
    int held_ = -1;
    BackButton back_;   // touch twin of B
};

class CountdownEditScene : public Scene {
public:
    CountdownEditScene(int id, bool isNew);
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return isNew_ ? "New Countdown" : "Edit Countdown"; }
    bool usesFocus() const override { return true; }

private:
    void close(App& app);
    void editTitle(App& app);
    int id_;
    bool isNew_;
    bool asked_ = false;     // a new countdown opens the title editor first
    bool abandon_ = false;   // ...and cancelling that discards it
    int held_ = -1;
};
