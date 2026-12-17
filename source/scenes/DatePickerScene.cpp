#include "scenes/DatePickerScene.hpp"

#include <3ds.h>
#include <cstdio>

#include "core/App.hpp"
#include "core/Date.hpp"
#include "core/Sound.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {
constexpr float kGridX = 12, kGridY = 64, kCellW = 42, kCellH = 22;
constexpr float kPrevX = 8, kNextX = 272, kNavY = 30, kNavW = 40, kNavH = 26;
constexpr float kBtnY = 204, kBtnH = 30;
constexpr float kCancelX = 8, kNoneX = 112, kOkX = 216, kBtnW = 96;
const char* const kDow[] = {"S", "M", "T", "W", "T", "F", "S"};
}

DatePickerScene::DatePickerScene(std::string title, int initial, bool allowNone, Callback onPick)
    : title_(std::move(title)), selected_(initial ? initial : date::today()), allowNone_(allowNone),
      onPick_(std::move(onPick))
{
    date::Ymd a = date::unpack(selected_);
    year_ = a.y;
    month_ = a.m;
}

int DatePickerScene::cellDate(int i) const
{
    const int first = date::weekday(year_, month_, 1);
    const int day = i - first + 1;
    if (day < 1 || day > date::daysInMonth(year_, month_)) return 0;
    return date::pack(year_, month_, day);
}

void DatePickerScene::close(App& app, int result)
{
    if (closed_) return;
    closed_ = true;
    sound::play(result >= 0 ? Sfx::Tap : Sfx::Close);
    app.pop();
    if (onPick_) onPick_(app, result);
}

void DatePickerScene::update(App& app, const Input& in, float)
{
    auto showSelected = [&]() {
        date::Ymd a = date::unpack(selected_);
        year_ = a.y;
        month_ = a.m;
    };
    if (in.repeated(KEY_LEFT)) { selected_ = date::addDays(selected_, -1); showSelected(); }
    if (in.repeated(KEY_RIGHT)) { selected_ = date::addDays(selected_, 1); showSelected(); }
    if (in.repeated(KEY_UP)) { selected_ = date::addDays(selected_, -7); showSelected(); }
    if (in.repeated(KEY_DOWN)) { selected_ = date::addDays(selected_, 7); showSelected(); }
    if (in.pressed(KEY_L) || in.tappedIn(kPrevX, kNavY, kNavW, kNavH)) {
        selected_ = date::addMonths(selected_, -1); showSelected(); sound::play(Sfx::Tap);
    }
    if (in.pressed(KEY_R) || in.tappedIn(kNextX, kNavY, kNavW, kNavH)) {
        selected_ = date::addMonths(selected_, 1); showSelected(); sound::play(Sfx::Tap);
    }

    for (int i = 0; i < 42; i++) {
        float x = kGridX + (i % 7) * kCellW, y = kGridY + (i / 7) * kCellH;
        int d = cellDate(i);
        if (d && in.tappedIn(x, y, kCellW, kCellH)) {
            if (d == selected_) { close(app, d); return; }   // second tap confirms
            selected_ = d;
            sound::play(Sfx::Tap);
        }
    }

    held_ = in.holdingIn(kCancelX, kBtnY, kBtnW, kBtnH) ? 0
          : (allowNone_ && in.holdingIn(kNoneX, kBtnY, kBtnW, kBtnH)) ? 1
          : in.holdingIn(kOkX, kBtnY, kBtnW, kBtnH) ? 2 : -1;
    if (in.pressed(KEY_A) || in.tappedIn(kOkX, kBtnY, kBtnW, kBtnH)) close(app, selected_);
    else if (in.pressed(KEY_B) || in.tappedIn(kCancelX, kBtnY, kBtnW, kBtnH)) close(app, -1);
    else if (allowNone_ && (in.pressed(KEY_Y) || in.tappedIn(kNoneX, kBtnY, kBtnW, kBtnH))) close(app, 0);
}

void DatePickerScene::drawTop(Gfx& g)
{
    g.setDepth(depth::kPanel);
    drawPanel(g, 60, 70, 280, 110);
    g.setDepth(depth::kContent);
    g.text(title_.c_str(), 200, 80, 0.5f, kInkSoft, Align::Center);
    g.text(date::formatLong(selected_).c_str(), 200, 104, 0.85f, kInk, Align::Center);
    g.text(date::relative(selected_).c_str(), 200, 140, 0.55f, kAccentDeep, Align::Center);
}

void DatePickerScene::drawBottom(Gfx& g)
{
    g.roundRectV(0, 0, 320, 260, 16, ui(hex(0xFFFFFF, 0xF6)), ui(hex(0xEEF3F8, 0xF6)));
    g.text(title_.c_str(), 160, 6, 0.45f, kInkSoft, Align::Center);

    char head[32];
    snprintf(head, sizeof head, "%s %d", date::monthShort(month_), year_);
    g.text(head, 160, kNavY + 3, 0.65f, kInk, Align::Center);
    drawChip(g, kPrevX, kNavY, kNavW, kNavH, "<", false, false, kAccentDeep);
    drawChip(g, kNextX, kNavY, kNavW, kNavH, ">", false, false, kAccentDeep);

    for (int c = 0; c < 7; c++)
        g.text(kDow[c], kGridX + c * kCellW + kCellW * 0.5f, kGridY - 14, 0.4f, kInkSoft, Align::Center);

    const int today = date::today();
    for (int i = 0; i < 42; i++) {
        const int d = cellDate(i);
        if (!d) continue;
        const float x = kGridX + (i % 7) * kCellW, y = kGridY + (i / 7) * kCellH;
        const float cx = x + kCellW * 0.5f, cy = y + kCellH * 0.5f;
        const bool sel = d == selected_;
        if (sel) g.roundRect(cx - 15, cy - 10, 30, 20, 10, kAccentDeep);
        else if (d == today) g.roundRect(cx - 15, cy - 10, 30, 20, 10, fade(kAccent, 0.2f));
        char n[4];
        snprintf(n, sizeof n, "%d", d % 100);
        g.text(n, cx, cy - g.lineHeight(0.5f) * 0.5f, 0.5f, sel ? kWhite : kInk, Align::Center);
    }

    drawChip(g, kCancelX, kBtnY, kBtnW, kBtnH, "Cancel", false, held_ == 0, kAccentDeep);
    if (allowNone_) drawChip(g, kNoneX, kBtnY, kBtnW, kBtnH, "No date", false, held_ == 1, kAccentDeep);
    drawChip(g, kOkX, kBtnY, kBtnW, kBtnH, "Choose", true, held_ == 2, kAccentDeep);
}
