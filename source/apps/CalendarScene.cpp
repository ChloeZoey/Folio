#include "apps/CalendarScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cstdio>
#include <memory>

#include "apps/ContactsScene.hpp"
#include "apps/DataStores.hpp"
#include "apps/TodoScene.hpp"
#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/Date.hpp"
#include "core/DebugOpen.hpp"
#include "core/Settings.hpp"
#include "core/Sound.hpp"
#include "apps/BeamScene.hpp"
#include "qr/QrShare.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "scenes/DatePickerScene.hpp"
#include "scenes/DialogScene.hpp"
#include "scenes/TextEditScene.hpp"
#include "ui/Focus.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {
const u32 kAccentCal = hex(0xDB4343);
const u32 kBirthdayColor = hex(0xC94F9B);
const u32 kTaskColor = hex(0x12A194);
const char* const kViews[] = {"Month", "Week", "Agenda"};
const char* const kDow1[] = {"S", "M", "T", "W", "T", "F", "S"};

constexpr float kTabY = 6, kTabH = 24;
constexpr float kNavY = 34, kNavH = 22;
constexpr float kGridX = 6, kGridY = 70, kCellW = 44, kCellH = 21;
constexpr float kWeekY = 36, kWeekRowH = 20;
constexpr float kBtnY = 204, kBtnH = 30;
constexpr int kAgendaDays = 60;

std::string timeRange(const Event& e)
{
    if (e.allDay) return "All day";
    char a[16], b[16];
    const bool h24 = settings().use24h;
    rtc::formatHM(a, sizeof a, e.start / 60, e.start % 60, h24);
    rtc::formatHM(b, sizeof b, (e.end / 60) % 24, e.end % 60, h24);
    return std::string(a) + " - " + b;
}

std::string timeOf(int minutes)
{
    char buf[16];
    rtc::formatHM(buf, sizeof buf, (minutes / 60) % 24, minutes % 60, settings().use24h);
    return buf;
}
} // namespace

uint32_t eventColor(int i)
{
    static const u32 k[kEventColorCount] = {hex(0xDB4343), hex(0xF0761C), hex(0x23A257),
                                            hex(0x2B72D2), hex(0x7D4ED3), hex(0x12A194)};
    return k[((i % kEventColorCount) + kEventColorCount) % kEventColorCount];
}

// ============================================================ CalendarScene

CalendarScene::CalendarScene() : selected_(date::today())
{
    list_.setBounds(6, 36, 308, 162);
    list_.setRowHeight(34);
    list_.setSelectFirst(true);
    list_.setDpadOnly(true);   // the Circle Pad scrolls the day on top
    if (debugFlag("/week")) view_ = 1;
    if (debugFlag("/agenda")) view_ = 2;
    refresh();
}

void CalendarScene::refresh()
{
    cache_.clear();
    cachedToday_ = date::today();
    buildAgenda();
}

void CalendarScene::select(int d)
{
    if (d == selected_) return;
    selected_ = d;
    if (view_ == 2) buildAgenda();
}

const std::vector<DayItem>& CalendarScene::itemsOn(int d)
{
    auto it = cache_.find(d);
    if (it != cache_.end()) return it->second;

    std::vector<DayItem> items;
    const date::Ymd ymd = date::unpack(d);
    for (const Event& e : events::all()) {
        if (!events::occursOn(e, d)) continue;
        items.push_back({DayItem::EventItem, e.id, e.title.empty() ? "Untitled" : e.title, timeRange(e),
                         eventColor(e.color), e.allDay ? -1 : e.start, false});
    }
    for (const Contact& c : contacts::all()) {
        if (!c.birthday) continue;
        const date::Ymd b = date::unpack(c.birthday);
        if (b.m != ymd.m || b.d != ymd.d || (b.y && b.y > ymd.y)) continue;
        std::string sub = b.y ? "Turns " + std::to_string(ymd.y - b.y) : "Birthday";
        items.push_back({DayItem::BirthdayItem, c.id, c.displayName() + "'s birthday", sub, kBirthdayColor, -2, false});
    }
    for (const Task& t : todos::all()) {
        if (t.due != d) continue;
        items.push_back({DayItem::TaskItem, t.id, t.title, t.done ? "To-do, done" : "To-do",
                         kTaskColor, 2000 + t.priority, t.done});
    }
    std::stable_sort(items.begin(), items.end(), [](const DayItem& a, const DayItem& b) { return a.sortKey < b.sortKey; });
    return cache_[d] = std::move(items);
}

void CalendarScene::buildAgenda()
{
    agenda_.clear();
    for (int i = 0; i < kAgendaDays; i++) {
        const int d = date::addDays(selected_, i);
        const auto& items = itemsOn(d);
        for (int k = 0; k < (int)items.size(); k++) agenda_.push_back({d, k, k == 0});
    }
    list_.setCount((int)agenda_.size());
}

void CalendarScene::openItem(App& app, const DayItem& item)
{
    sound::play(Sfx::Open);
    if (item.kind == DayItem::EventItem) app.push(std::make_unique<EventEditScene>(item.id, false));
    else if (item.kind == DayItem::TaskItem) app.push(std::make_unique<TaskEditScene>(item.id));
    else app.push(std::make_unique<ContactEditScene>(item.id, false));
}

void CalendarScene::itemMenu(App& app, const DayItem& item)
{
    const bool event = item.kind == DayItem::EventItem;
    std::vector<std::string> opts{"Open"};
    if (event) opts.push_back("Beam\u2026");
    if (event) opts.push_back("Show as QR code");
    if (event) opts.push_back("!Delete");
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>(item.title, opts, [this, item](App& a, int choice) {
        if (choice == 0) openItem(a, item);
        else if (choice == 1) {
            if (const Event* e = events::find(item.id)) {
                beam::Item it;
                it.kind = beam::Kind::Event;
                it.event = *e;
                beamui::sendSheet(a, it);
            }
        } else if (choice == 2) {
            if (const Event* e = events::find(item.id)) qrshare::show(a, qrshare::fromEvent(*e));
        } else if (choice == 3) {
            const int id = item.id;
            a.push(std::make_unique<DialogScene>("Delete event?", "\"" + item.title + "\" will be removed.",
                "Delete", "Cancel", [this, id](App&, bool ok) {
                    if (!ok) return;
                    auto& v = events::all();
                    v.erase(std::remove_if(v.begin(), v.end(), [id](const Event& x) { return x.id == id; }), v.end());
                    events::save();
                    refresh();
                }, true));
        }
    }));
}

void CalendarScene::newEvent(App& app)
{
    Event e;
    e.id = events::newId();
    e.date = selected_;
    if (selected_ == date::today()) {   // start at the next whole hour
        const LocalTime now = rtc::now();
        e.start = std::min(22, now.hour + 1) * 60;
        e.end = e.start + 60;
    }
    events::all().push_back(e);
    sound::play(Sfx::Open);
    app.push(std::make_unique<EventEditScene>(e.id, true));
}

void CalendarScene::openDay(App& app)
{
    const std::vector<DayItem> items = itemsOn(selected_);   // copy: the cache may change
    if (items.empty()) {
        newEvent(app);
        return;
    }
    std::vector<std::string> opts;
    for (const DayItem& it : items) opts.push_back(it.title);
    opts.push_back("+ New event");
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>(date::formatShort(selected_), opts, [this, items](App& a, int choice) {
        if (choice < 0) return;
        if (choice == (int)items.size()) newEvent(a);
        else openItem(a, items[choice]);
    }));
}

void CalendarScene::update(App& app, const Input& in, float dt)
{
    const bool backTap = back_.update(in);
    if (date::today() != cachedToday_) refresh();   // crossed midnight
    day_.update(dt);

    int hit = segmentedHit(in, kBackRight, kTabY, 314 - kBackRight, kTabH, 3);
    if (in.pressed(KEY_SELECT)) hit = (view_ + 1) % 3;
    if (hit >= 0 && hit != view_) {
        view_ = hit;
        if (view_ == 2) { buildAgenda(); list_.setSelected(0); }
        sound::play(Sfx::Toggle);
    }

    held_ = in.holdingIn(8, kBtnY, 200, kBtnH) ? 0 : in.holdingIn(212, kBtnY, 100, kBtnH) ? 1 : -1;
    if (in.pressed(KEY_X) || in.tappedIn(8, kBtnY, 200, kBtnH)) { newEvent(app); return; }
    // Today: Y in month and week; in the agenda Y is the item menu (as in
    // other lists), so D-pad left goes to today there.
    const bool agendaMenu = view_ == 2 && !agenda_.empty();
    const bool todayKey = agendaMenu ? in.pressed(KEY_DLEFT) : in.pressed(KEY_Y);
    if (todayKey || in.tappedIn(212, kBtnY, 100, kBtnH)) {
        select(date::today());
        if (view_ == 2) list_.setSelected(0);
        sound::play(Sfx::Tap);
    }
    if ((in.pressed(KEY_B) || backTap)) {
        sound::play(Sfx::Close);
        app.pop();
        return;
    }

    if (view_ == 2) {
        if (in.pressed(KEY_L)) { select(date::addDays(selected_, -7)); list_.setSelected(0); sound::play(Sfx::Tap); }
        if (in.pressed(KEY_R)) { select(date::addDays(selected_, 7)); list_.setSelected(0); sound::play(Sfx::Tap); }
        int picked = list_.update(in, dt);
        if (picked >= 0 && picked < (int)agenda_.size()) {
            const AgendaRow r = agenda_[picked];
            const DayItem item = itemsOn(r.date)[r.index];
            openItem(app, item);
            return;
        }
        const int lp = list_.longPressed();
        if (lp >= 0 && lp < (int)agenda_.size()) {
            const AgendaRow r = agenda_[lp];
            itemMenu(app, itemsOn(r.date)[r.index]);
            return;
        }
        if (agendaMenu && in.pressed(KEY_Y)) {
            const AgendaRow r = agenda_[std::min(list_.selected(), (int)agenda_.size() - 1)];
            itemMenu(app, itemsOn(r.date)[r.index]);
        }
        return;
    }

    // Month and week: D-pad walks days, L/R jumps by month (or week). The
    // Circle Pad is left to scroll the day on top.
    if (in.repeated(KEY_DLEFT)) select(date::addDays(selected_, -1));
    if (in.repeated(KEY_DRIGHT)) select(date::addDays(selected_, 1));
    if (in.repeated(KEY_DUP)) select(date::addDays(selected_, view_ == 0 ? -7 : -1));
    if (in.repeated(KEY_DDOWN)) select(date::addDays(selected_, view_ == 0 ? 7 : 1));
    const bool prev = in.pressed(KEY_L) || in.tappedIn(6, kNavY, 40, kNavH);
    const bool next = in.pressed(KEY_R) || in.tappedIn(274, kNavY, 40, kNavH);
    if (prev || next) {
        sound::play(Sfx::Tap);
        if (view_ == 0) select(date::addMonths(selected_, next ? 1 : -1));
        else select(date::addDays(selected_, next ? 7 : -7));
    }
    if (in.pressed(KEY_A)) { openDay(app); return; }

    if (view_ == 0) {
        const date::Ymd s = date::unpack(selected_);
        const int first = date::weekday(s.y, s.m, 1);
        for (int i = 0; i < 42; i++) {
            const int day = i - first + 1;
            if (day < 1 || day > date::daysInMonth(s.y, s.m)) continue;
            if (!in.tappedIn(kGridX + (i % 7) * kCellW, kGridY + (i / 7) * kCellH, kCellW, kCellH)) continue;
            const int d = date::pack(s.y, s.m, day);
            if (d == selected_) { openDay(app); return; }
            select(d);
            sound::play(Sfx::Tap);
        }
    } else {
        const date::Ymd s = date::unpack(selected_);
        const int weekStart = date::addDays(selected_, -date::weekday(s.y, s.m, s.d));
        for (int i = 0; i < 7; i++) {
            if (!in.tappedIn(6, kWeekY + 26 + i * kWeekRowH, 308, kWeekRowH)) continue;
            const int d = date::addDays(weekStart, i);
            if (d == selected_) { openDay(app); return; }
            select(d);
            sound::play(Sfx::Tap);
        }
    }
}

void CalendarScene::drawTop(Gfx& g)
{
    // In the agenda, show the day of the selected row and highlight its item.
    int shown = selected_, highlight = -1;
    if (view_ == 2 && !agenda_.empty()) {
        const AgendaRow& r = agenda_[std::min(list_.selected(), (int)agenda_.size() - 1)];
        shown = r.date;
        highlight = r.index;
    }
    const date::Ymd s = date::unpack(shown);
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 28, 372, 204);

    // Date block on the left, like a tear-off desk calendar.
    g.setDepth((depth::kContent + depth::kHero) * 0.5f);
    g.roundRect(26, 40, 96, 104, 12, kShadow);
    g.roundRect(26, 38, 96, 104, 12, ui(kWhite));
    g.roundRect(26, 38, 96, 28, 12, kAccentCal);
    g.rect(26, 54, 96, 12, kAccentCal);
    g.text(date::monthShort(s.m), 74, 42, 0.55f, kWhite, Align::Center);
    char num[12];
    snprintf(num, sizeof num, "%d", s.d);
    g.text(num, 74, 68, 1.5f, kInk, Align::Center);
    g.text(rtc::weekdayName(date::weekday(s.y, s.m, s.d)), 74, 120, 0.45f, kInkSoft, Align::Center);

    g.setDepth(depth::kContent);
    const std::string rel = date::relative(shown);
    g.text(rel.c_str(), 74, 154, 0.5f, kAccentCal, Align::Center);
    char year[8];
    snprintf(year, sizeof year, "%d", s.y);
    g.text(year, 74, 174, 0.45f, kInkSoft, Align::Center);

    const auto& items = itemsOn(shown);
    if (items.empty()) {
        g.text("Nothing scheduled", 256, 104, 0.6f, kInkSoft, Align::Center);
        g.text("Press  to add an event", 256, 130, 0.45f, kInkSoft, Align::Center);
        return;
    }
    // A long day scrolls with the Circle Pad; the agenda's highlighted item
    // is kept in view.
    constexpr float kRowH = 27;
    const bool newDay = day_.follow(shown);
    if (newDay || highlight != highlight_) {
        highlight_ = highlight;
        if (highlight >= 0) day_.show(highlight * kRowH, (highlight + 1) * kRowH + 4);
    }
    float y = day_.begin(g, 128, 36, 256, 194) + 4;
    for (int i = 0; i < (int)items.size(); i++, y += kRowH) {
        if (!day_.visible(y, kRowH)) continue;
        const DayItem& it = items[i];
        if (i == highlight) g.roundRect(132, y, 246, kRowH, 6, fade(it.color, 0.16f));
        g.roundRect(136, y + 2, 4, 22, 2, it.color);
        day_.clip(g, 146, y, 232, 26);
        g.textFit(it.title.c_str(), 146, y, 228, 0.5f, it.done ? kInkSoft : kInk);
        g.textFit(it.sub.c_str(), 146, y + 15, 228, 0.38f, kInkSoft);
        day_.unclip(g);
    }
    day_.end(g, y + 2);
}

void CalendarScene::drawMonth(Gfx& g)
{
    const date::Ymd s = date::unpack(selected_);
    char head[32];
    snprintf(head, sizeof head, "%s %d", rtc::monthName(s.m - 1), s.y);
    drawChip(g, 6, kNavY, 40, kNavH, "<", false, false, kAccentCal);
    drawChip(g, 274, kNavY, 40, kNavH, ">", false, false, kAccentCal);
    g.text(head, 160, kNavY + 2, 0.6f, kInk, Align::Center);
    for (int c = 0; c < 7; c++)
        g.text(kDow1[c], kGridX + c * kCellW + kCellW * 0.5f, kGridY - 11, 0.35f, kInkSoft, Align::Center);

    const int first = date::weekday(s.y, s.m, 1);
    const int days = date::daysInMonth(s.y, s.m);
    const int today = date::today();
    for (int i = 0; i < 42; i++) {
        const int day = i - first + 1;
        if (day < 1 || day > days) continue;
        const int d = date::pack(s.y, s.m, day);
        const float x = kGridX + (i % 7) * kCellW, y = kGridY + (i / 7) * kCellH;
        const float cx = x + kCellW * 0.5f;
        const bool sel = d == selected_;
        if (sel) g.roundRect(x + 3, y + 1, kCellW - 6, kCellH - 2, 8, kAccentCal);
        else if (d == today) g.roundRect(x + 3, y + 1, kCellW - 6, kCellH - 2, 8, fade(kAccentCal, 0.18f));
        char n[12];
        snprintf(n, sizeof n, "%d", day);
        g.text(n, cx, y + 1, 0.45f, sel ? kWhite : (i % 7 == 0 ? lerp(kInk, kAccentCal, 0.5f) : kInk), Align::Center);
        const auto& items = itemsOn(d);
        const int dots = std::min(3, (int)items.size());
        for (int k = 0; k < dots; k++)
            g.circle(cx - (dots - 1) * 3.5f + k * 7, y + kCellH - 4, 2, sel ? kWhite : items[k].color);
    }
}

void CalendarScene::drawWeek(Gfx& g)
{
    const date::Ymd s = date::unpack(selected_);
    const int weekStart = date::addDays(selected_, -date::weekday(s.y, s.m, s.d));
    const int weekEnd = date::addDays(weekStart, 6);
    const date::Ymd a = date::unpack(weekStart), b = date::unpack(weekEnd);
    char head[48];
    if (a.m == b.m && date::dayFirst()) snprintf(head, sizeof head, "%d - %d %s", a.d, b.d, date::monthShort(a.m));
    else if (a.m == b.m) snprintf(head, sizeof head, "%s %d - %d", date::monthShort(a.m), a.d, b.d);
    else snprintf(head, sizeof head, "%s - %s", date::monthDay(a.m, a.d).c_str(), date::monthDay(b.m, b.d).c_str());
    drawChip(g, 6, kNavY, 40, kNavH, "<", false, false, kAccentCal);
    drawChip(g, 274, kNavY, 40, kNavH, ">", false, false, kAccentCal);
    g.text(head, 160, kNavY + 2, 0.6f, kInk, Align::Center);

    const int today = date::today();
    for (int i = 0; i < 7; i++) {
        const int d = date::addDays(weekStart, i);
        const date::Ymd dd = date::unpack(d);
        const float y = kWeekY + 26 + i * kWeekRowH;
        const bool sel = d == selected_;
        g.roundRect(6, y + 1, 308, kWeekRowH - 2, 8,
                    sel ? ui(hex(0xFFFFFF, 0xF4)) : ui(hex(0xFFFFFF, d == today ? 0xB0 : 0x70)));
        if (sel) g.roundRect(6, y + 1, 4, kWeekRowH - 2, 2, kAccentCal);
        char label[16];
        snprintf(label, sizeof label, "%s %d", date::weekdayShort(i), dd.d);
        g.text(label, 16, y + 2, 0.45f, d == today ? kAccentCal : kInk);
        const auto& items = itemsOn(d);
        // Up to two titles, then "+N" for the rest (kept clear of the titles).
        const int shown = std::min(2, (int)items.size());
        char more[16] = "";
        if ((int)items.size() > shown) snprintf(more, sizeof more, "+%d", (int)items.size() - shown);
        const float right = more[0] ? 306 - g.textWidth(more, 0.42f) - 6 : 310;
        float x = 70;
        g.clip(70, y, right - 70, kWeekRowH);
        for (int k = 0; k < shown; k++) {
            const DayItem& it = items[k];
            g.roundRect(x, y + 4, 3, 12, 1.5f, it.color);
            x += 7;
            // The first title leaves room for the second when there is one.
            const float maxW = (k == 0 && shown == 2) ? std::max(40.0f, (right - x) * 0.55f) : right - x;
            x += g.textFit(it.title.c_str(), x, y + 3, maxW, 0.42f, it.done ? kInkSoft : kInk) + 12;
        }
        g.unclip();
        if (more[0]) g.text(more, 306, y + 3, 0.42f, kInkSoft, Align::Right);
    }
}

void CalendarScene::drawAgenda(Gfx& g)
{
    if (agenda_.empty()) {
        drawEmptyState(g, 160, 117, "Nothing in the next 60 days", "Press  to add an event");
        return;
    }
    const int pressed = list_.pressedRow();
    list_.draw(g, [&](Gfx& g, int i, float x, float y, float w, float h, bool sel) {
        const AgendaRow& r = agenda_[i];
        const DayItem& it = itemsOn(r.date)[r.index];
        if (r.firstOfDay) {
            const date::Ymd d = date::unpack(r.date);
            char n[12];
            snprintf(n, sizeof n, "%d", d.d);
            const bool today = r.date == date::today();
            g.text(date::weekdayShort(date::weekday(d.y, d.m, d.d)), x + 22, y + 2, 0.38f,
                   today ? kAccentCal : kInkSoft, Align::Center);
            g.text(n, x + 22, y + 12, 0.6f, today ? kAccentCal : kInk, Align::Center);
        }
        g.roundRect(x + 46, y + 2, w - 54, h - 4, 9,
                    sel ? ui(hex(0xFFFFFF, 0xF0)) : (i == pressed ? ui(hex(0xFFFFFF, 0xC0)) : ui(hex(0xFFFFFF, 0x88))));
        g.roundRect(x + 50, y + 7, 3, h - 14, 1.5f, it.color);
        g.clip(x + 58, y, w - 70, h);
        g.textFit(it.title.c_str(), x + 58, y + 3, w - 72, 0.48f, it.done ? kInkSoft : kInk);
        g.textFit(it.sub.c_str(), x + 58, y + 18, w - 72, 0.38f, kInkSoft);
        g.unclip();
    });
}

void CalendarScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    drawSegmented(g, kBackRight, kTabY, 314 - kBackRight, kTabH, kViews, 3, view_, kAccentCal);
    if (view_ == 0) drawMonth(g);
    else if (view_ == 1) drawWeek(g);
    else drawAgenda(g);
    drawButton(g, 8, kBtnY, 200, kBtnH, "+  New event", held_ == 0, kAccentCal);
    // The chip names its key: Y, or D-pad left in the agenda (Y is the item menu there).
    drawChip(g, 212, kBtnY, 100, kBtnH, view_ == 2 && !agenda_.empty() ? "\uE07B Today" : "\uE003 Today",
             false, held_ == 1, kAccentCal);
}

// =========================================================== EventEditScene

namespace {
constexpr float kFX = 8, kFW = 304;
constexpr float kTitleY = 6, kTitleH = 36;
constexpr float kDateY = 48, kRowH = 28;
constexpr float kTimeY = 84;
constexpr float kRepY = 134, kColY = 170;
constexpr float kEBtnY = 202, kEBtnH = 32;

void bump(Event& e, int which, int delta)   // which: 0 start (keeps length), 1 end
{
    if (which == 0) {
        const int len = e.end - e.start;
        e.start = std::clamp(e.start + delta, 0, 24 * 60 - 15);
        e.end = std::min(24 * 60, e.start + len);
    } else {
        e.end = std::clamp(e.end + delta, e.start + 15, 24 * 60);
    }
}
} // namespace

EventEditScene::EventEditScene(int eventId, bool isNew) : id_(eventId), isNew_(isNew) {}

void EventEditScene::close(App& app)
{
    Event* e = events::find(id_);
    if (e && isNew_ && e->title.empty()) {   // abandoned new event
        auto& v = events::all();
        const int id = id_;
        v.erase(std::remove_if(v.begin(), v.end(), [id](const Event& x) { return x.id == id; }), v.end());
    }
    events::save();
    sound::play(Sfx::Close);
    app.pop();
}

void EventEditScene::update(App& app, const Input& in, float)
{
    Event* e = events::find(id_);
    if (!e) { app.pop(); return; }
    const int id = id_;

    held_ = -1;
    if (in.holdingIn(kFX, kTitleY, kFW, kTitleH)) held_ = 0;
    if (in.holdingIn(kFX, kDateY, 200, kRowH)) held_ = 1;
    if (in.holdingIn(8, kEBtnY, 96, kEBtnH)) held_ = 2;
    if (in.holdingIn(216, kEBtnY, 96, kEBtnH)) held_ = 3;

    if (in.tappedIn(kFX, kTitleY, kFW, kTitleH) || (isNew_ && e->title.empty() && in.pressed(KEY_X))) {
        sound::play(Sfx::Open);
        app.push(std::make_unique<TextEditScene>("Event", e->title, TextEditScene::SingleLine, 60,
            [id](App&, bool saved, const std::string& text) {
                if (Event* x = events::find(id); x && saved) x->title = text;
            }));
        return;
    }
    if (in.pressed(KEY_X)) {
        sound::play(Sfx::Open);
        app.push(std::make_unique<TextEditScene>("Event notes", e->notes, TextEditScene::MultiLine, 1000,
            [id](App&, bool saved, const std::string& text) {
                if (Event* x = events::find(id); x && saved) x->notes = text;
            }));
        return;
    }
    if (in.tappedIn(kFX, kDateY, 200, kRowH)) {
        sound::play(Sfx::Open);
        app.push(std::make_unique<DatePickerScene>("Event date", e->date, false, [id](App&, int d) {
            if (Event* x = events::find(id); x && d > 0) x->date = d;
        }));
        return;
    }
    if (in.tappedIn(214, kDateY, 98, kRowH)) { e->allDay = !e->allDay; sound::play(Sfx::Toggle); }

    if (!e->allDay) {
        // [-] start [+]   [-] end [+]
        const float half = kFW / 2;
        for (int w = 0; w < 2; w++) {
            const float x = kFX + w * half;
            if (in.tappedIn(x, kTimeY, 32, kRowH)) { bump(*e, w, -15); sound::play(Sfx::Tap); }
            if (in.tappedIn(x + half - 36, kTimeY, 32, kRowH)) { bump(*e, w, 15); sound::play(Sfx::Tap); }
        }
        // Circle Pad (the D-pad moves the focus highlight here).
        if (in.repeated(KEY_LEFT)) { bump(*e, 0, -15); sound::play(Sfx::Tap); }
        if (in.repeated(KEY_RIGHT)) { bump(*e, 0, 15); sound::play(Sfx::Tap); }
        if (in.repeated(KEY_DOWN)) { bump(*e, 1, -15); sound::play(Sfx::Tap); }
        if (in.repeated(KEY_UP)) { bump(*e, 1, 15); sound::play(Sfx::Tap); }
    }

    for (int r = 0; r < events::kRepeatCount; r++) {
        const float w = kFW / events::kRepeatCount;
        if (in.tappedIn(kFX + r * w, kRepY, w - 4, 26)) { e->repeat = r; sound::play(Sfx::Toggle); }
    }
    if (in.pressed(KEY_R)) { e->repeat = (e->repeat + 1) % events::kRepeatCount; sound::play(Sfx::Toggle); }
    for (int c = 0; c < kEventColorCount; c++) {
        if (in.tappedIn(kFX + 70 + c * 38, kColY, 34, 24)) { e->color = c; sound::play(Sfx::Tap); }
    }
    if (in.pressed(KEY_L)) { e->color = (e->color + 1) % kEventColorCount; sound::play(Sfx::Toggle); }

    if (!isNew_ && (in.pressed(KEY_Y) || in.tappedIn(8, kEBtnY, 96, kEBtnH))) {
        std::string msg = "\"" + (e->title.empty() ? std::string("Untitled") : e->title) + "\" will be removed";
        msg += e->repeat ? ", including every repeat." : ".";
        sound::play(Sfx::Open);
        app.push(std::make_unique<DialogScene>("Delete event?", msg, "Delete", "Cancel", [id](App& a, bool ok) {
            if (!ok) return;
            auto& v = events::all();
            v.erase(std::remove_if(v.begin(), v.end(), [id](const Event& x) { return x.id == id; }), v.end());
            events::save();
            a.pop();
        }, true));
        return;
    }
    if (in.pressed(KEY_A | KEY_B) || in.tappedIn(216, kEBtnY, 96, kEBtnH)) close(app);
}

void EventEditScene::drawTop(Gfx& g)
{
    const Event* e = events::find(id_);
    if (!e) return;
    g.setDepth(depth::kPanel);
    drawPanel(g, 20, 30, 360, 196);
    g.setDepth(depth::kContent);
    g.rect(20, 40, 4, 176, eventColor(e->color));
    g.textFit(e->title.empty() ? "Untitled event" : e->title.c_str(), 38, 40, 334, 0.8f, e->title.empty() ? kInkSoft : kInk);
    g.text(date::formatLong(e->date).c_str(), 38, 76, 0.55f, kInk);
    g.text(timeRange(*e).c_str(), 38, 98, 0.55f, kInkSoft);
    std::string rep = e->repeat ? std::string("Repeats ") + events::repeatName(e->repeat) : "Does not repeat";
    for (char& c : rep) if (&c != &rep[0] && c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    g.text(rep.c_str(), 38, 120, 0.5f, kInkSoft);
    g.textWrapped(e->notes.empty() ? "Press  to add notes" : e->notes.c_str(), 38, 146, 0.45f,
                  e->notes.empty() ? fade(kInkSoft, 0.7f) : kInk, 330);
    g.text(e->notes.empty() ? "\uE001 Done   \uE004 Color   \uE005 Repeat   \uE077 Time"
                            : "\uE001 Done   \uE002 Notes   \uE004 Color   \uE005 Repeat   \uE077 Time", 200, 206, 0.4f, kInkSoft, Align::Center);
}

void EventEditScene::drawBottom(Gfx& g)
{
    const Event* e = events::find(id_);
    if (!e) return;
    const u32 accent = eventColor(e->color);

    focus::add(kFX, kTitleY, kFW, kTitleH);
    focus::add(kFX, kDateY, 200, kRowH);
    g.roundRect(kFX, kTitleY, kFW, kTitleH, 10, held_ == 0 ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xE8)));
    g.text("EVENT", kFX + 10, kTitleY + 2, 0.38f, kInkSoft);
    g.textFit(e->title.empty() ? "Tap to name it" : e->title.c_str(), kFX + 10, kTitleY + 15, kFW - 20, 0.52f,
              e->title.empty() ? fade(kInkSoft, 0.7f) : kInk);

    g.roundRect(kFX, kDateY, 200, kRowH, 10, held_ == 1 ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xE8)));
    g.text(date::formatShort(e->date).c_str(), kFX + 10, kDateY + 6, 0.5f, kInk);
    drawChip(g, 214, kDateY, 98, kRowH, "All day", e->allDay, false, accent);

    const float half = kFW / 2;
    for (int w = 0; w < 2; w++) {
        const float x = kFX + w * half;
        if (e->allDay) {
            g.roundRect(x, kTimeY, half - 4, kRowH, 10, ui(hex(0xFFFFFF, 0x60)));
            g.text(w ? "End" : "Start", x + (half - 4) * 0.5f, kTimeY + 7, 0.45f, kInkSoft, Align::Center);
            continue;
        }
        g.text(w ? "ENDS" : "STARTS", x + (half - 4) * 0.5f, kTimeY - 13, 0.35f, kInkSoft, Align::Center);
        drawChip(g, x, kTimeY, 32, kRowH, "-", false, false, accent);
        drawChip(g, x + half - 36, kTimeY, 32, kRowH, "+", false, false, accent);
        g.text(timeOf(w ? e->end : e->start).c_str(), x + (half - 4) * 0.5f, kTimeY + 6, 0.52f, kInk, Align::Center);
    }

    g.text("REPEAT", kFX + 2, kRepY - 13, 0.35f, kInkSoft);
    for (int r = 0; r < events::kRepeatCount; r++) {
        const float w = kFW / events::kRepeatCount;
        drawChip(g, kFX + r * w, kRepY, w - 4, 26, events::repeatName(r), e->repeat == r, false, accent);
    }

    g.text("COLOR", kFX + 2, kColY + 5, 0.4f, kInkSoft);
    for (int c = 0; c < kEventColorCount; c++) {
        const float cx = kFX + 70 + c * 38 + 17, cy = kColY + 12;
        focus::add(kFX + 70 + c * 38, kColY, 34, 24);
        if (c == e->color) g.circle(cx, cy, 12, fade(eventColor(c), 0.35f));
        g.circle(cx, cy, 8, eventColor(c));
    }

    if (!isNew_) drawButton(g, 8, kEBtnY, 96, kEBtnH, "Delete", held_ == 2, kDanger);
    drawButton(g, 216, kEBtnY, 96, kEBtnH, "Done", held_ == 3, accent);
}
