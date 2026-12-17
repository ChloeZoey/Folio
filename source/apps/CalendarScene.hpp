#pragma once
// Calendar: month / week / agenda views on the touch screen; the selected
// day's schedule on top. Shows events, to-dos due that day and birthdays.
// The D-pad walks days (or agenda rows), the Circle Pad scrolls a long day.

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "core/Scene.hpp"
#include "ui/Widgets.hpp"
#include "ui/ListView.hpp"
#include "ui/TopScroll.hpp"

struct DayItem {
    enum Kind { EventItem, TaskItem, BirthdayItem } kind;
    int id;
    std::string title;
    std::string sub;
    uint32_t color;
    int sortKey;
    bool done;
};

uint32_t eventColor(int index);
constexpr int kEventColorCount = 6;

class CalendarScene : public Scene {
public:
    CalendarScene();
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Calendar"; }
    void onResume(App& app) override { (void)app; refresh(); }

    // Adds an event on the selected day and opens its editor (X); also used
    // by the quick menu.
    void newEvent(App& app);
    void showAgenda() { view_ = 2; buildAgenda(); list_.setSelected(0); }   // launcher quick action

private:
    void refresh();
    void select(int date);
    void buildAgenda();
    const std::vector<DayItem>& itemsOn(int date);
    void openDay(App& app);
    void openItem(App& app, const DayItem& item);
    void itemMenu(App& app, const DayItem& item);   // long press in the agenda

    void drawMonth(Gfx& g);
    void drawWeek(Gfx& g);
    void drawAgenda(Gfx& g);

    int view_ = 0;              // 0 month, 1 week, 2 agenda
    int selected_;
    int cachedToday_ = 0;
    std::map<int, std::vector<DayItem>> cache_;
    struct AgendaRow { int date; int index; bool firstOfDay; };
    std::vector<AgendaRow> agenda_;
    ListView list_;
    TopScroll day_;             // the shown day's items on top
    int highlight_ = -1;        // agenda item last scrolled into view there
    int held_ = -1;
    BackButton back_;   // touch twin of B
};

class EventEditScene : public Scene {
public:
    EventEditScene(int eventId, bool isNew);
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return isNew_ ? "New Event" : "Edit Event"; }
    bool usesFocus() const override { return true; }

private:
    void close(App& app);
    int id_;
    bool isNew_;
    int held_ = -1;
};
