#include "apps/TodoScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cstdio>
#include <memory>

#include "apps/DataStores.hpp"
#include "core/App.hpp"
#include "core/Date.hpp"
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
#include "ui/TopScroll.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {
const u32 kAccentTodo = hex(0x12A194);
const char* const kTabs[] = {"Today", "Upcoming", "Someday", "Done"};
constexpr float kTabX = 40, kTabY = 6, kTabW = 274, kTabH = 26;
constexpr float kListY = 38, kListH = 160, kRowH = 40, kCheckW = 44;
constexpr float kAddX = 8, kAddY = 204, kAddW = 304, kAddH = 30;

u32 priorityColor(int p)
{
    static const u32 k[] = {hex(0xE5484D), hex(0xF0832A), hex(0xE6B422), hex(0x3E9BDC), hex(0x9AA6B2)};
    return k[std::clamp(p, 1, 5) - 1];
}

const char* priorityName(int p)
{
    static const char* const k[] = {"Urgent", "High", "Normal", "Low", "Whenever"};
    return k[std::clamp(p, 1, 5) - 1];
}

void drawCheckbox(Gfx& g, float x, float y, float s, bool checked, u32 accent)
{
    if (checked) {
        g.roundRect(x, y, s, s, 6, accent);
        g.line(x + s * 0.22f, y + s * 0.52f, x + s * 0.42f, y + s * 0.72f, 2.6f, kWhite);
        g.line(x + s * 0.42f, y + s * 0.72f, x + s * 0.78f, y + s * 0.3f, 2.6f, kWhite);
    } else {
        g.roundRect(x, y, s, s, 6, inkA(0x50));
        g.roundRect(x + 2, y + 2, s - 4, s - 4, 4.5f, ui(hex(0xFFFFFF)));
    }
}

std::string dueLabel(const Task& t)
{
    if (t.done) return t.doneOn ? "Done " + date::relative(t.doneOn) : "Done";
    if (!t.due) return "";
    if (t.due < date::today()) return "Overdue · " + date::formatShort(t.due);
    return date::relative(t.due);
}
} // namespace

// ================================================================ TodoScene

TodoScene::TodoScene()
{
    list_.setBounds(6, kListY, 308, kListH);
    list_.setRowHeight(kRowH);
    list_.setSelectFirst(true);
    list_.setDpadOnly(true);
    refresh();
}

void TodoScene::refresh()
{
    rows_ = todos::inGroup((todos::Group)tab_);
    list_.setCount((int)rows_.size());
}

int TodoScene::selectedTask() const
{
    if (rows_.empty()) return -1;
    return rows_[std::min(list_.selected(), (int)rows_.size() - 1)];
}

void TodoScene::toggle(int taskIndex)
{
    Task& t = todos::all()[taskIndex];
    t.done = !t.done;
    t.doneOn = t.done ? date::today() : 0;
    todos::save();
    sound::play(t.done ? Sfx::Success : Sfx::Toggle);
    if (t.done) flash_ = 0.6f;
    refresh();
}

void TodoScene::quickAdd(App& app)
{
    const int group = tab_;
    sound::play(Sfx::Open);
    app.push(std::make_unique<TextEditScene>(
        "New task", "", TextEditScene::SingleLine, 80,
        [this, group](App&, bool saved, const std::string& text) {
            if (!saved || text.empty()) return;
            Task t;
            t.id = todos::newId();
            t.title = text;
            if (group == todos::Today) t.due = date::today();
            else if (group == todos::Upcoming) t.due = date::addDays(date::today(), 1);
            todos::all().push_back(t);
            todos::save();
            refresh();
            for (int i = 0; i < (int)rows_.size(); i++)
                if (todos::all()[rows_[i]].id == t.id) list_.setSelected(i);
        }));
}

void TodoScene::taskMenu(App& app, int taskIndex)
{
    const Task& t = todos::all()[taskIndex];
    const int id = t.id;
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>(t.title,
        std::vector<std::string>{t.done ? "Mark not done" : "Mark done", "Edit", "Beam\u2026", "Show as QR code", "!Delete"},
        [this, id](App& a, int choice) {
            int idx = -1;
            auto& v = todos::all();
            for (int i = 0; i < (int)v.size(); i++) if (v[i].id == id) idx = i;
            if (idx < 0 || choice < 0) return;
            if (choice == 0) toggle(idx);
            else if (choice == 1) a.push(std::make_unique<TaskEditScene>(id));
            else if (choice == 2) {
                beam::Item it;
                it.kind = beam::Kind::Task;
                it.task = v[idx];
                beamui::sendSheet(a, it);
            } else if (choice == 3) {
                qrshare::show(a, qrshare::fromTask(v[idx]));
            } else {
                a.push(std::make_unique<DialogScene>("Delete task?", "\"" + v[idx].title + "\" will be removed.",
                    "Delete", "Cancel", [this, id](App&, bool ok) {
                        if (!ok) return;
                        auto& w = todos::all();
                        w.erase(std::remove_if(w.begin(), w.end(), [id](const Task& x) { return x.id == id; }), w.end());
                        todos::save();
                        refresh();
                    }, true));
            }
        }));
}

void TodoScene::update(App& app, const Input& in, float dt)
{
    const bool backTap = back_.update(in);
    if (flash_ > 0) flash_ -= dt;
    int hit = segmentedHit(in, kTabX, kTabY, kTabW, kTabH, 4);
    if (in.pressed(KEY_L)) hit = (tab_ + 3) % 4;
    if (in.pressed(KEY_R)) hit = (tab_ + 1) % 4;
    if (hit >= 0 && hit != tab_) {
        tab_ = hit;
        list_.setSelected(0);
        refresh();
        sound::play(Sfx::Toggle);
    }

    // A tap in the checkbox column completes instead of opening.
    int checkRow = -1;
    if (in.tap && in.startX < 6 + kCheckW) checkRow = list_.rowAt(in.x, in.y);
    int picked = list_.update(in, dt);
    detail_.update(dt);
    if (checkRow >= 0) {
        list_.setSelected(checkRow, false);
        toggle(rows_[checkRow]);
        return;
    }
    if (list_.longPressed() >= 0 && list_.longPressed() < (int)rows_.size()) {
        taskMenu(app, rows_[list_.longPressed()]);
        return;
    }
    if (in.pressed(KEY_Y) && selectedTask() >= 0) {
        taskMenu(app, selectedTask());
        return;
    }
    if (picked >= 0 && picked < (int)rows_.size()) {
        sound::play(Sfx::Open);
        app.push(std::make_unique<TaskEditScene>(todos::all()[rows_[picked]].id));
        return;
    }

    held_ = in.holdingIn(kAddX, kAddY, kAddW, kAddH) ? 0 : -1;
    if (in.pressed(KEY_X) || in.tappedIn(kAddX, kAddY, kAddW, kAddH)) {
        quickAdd(app);
    } else if ((in.pressed(KEY_B) || backTap)) {
        sound::play(Sfx::Close);
        app.pop();
    }
}

void TodoScene::drawTop(Gfx& g)
{
    const int today = date::today();
    int dueToday = 0, overdue = 0, upcoming = 0, doneToday = 0;
    for (const Task& t : todos::all()) {
        if (t.done) { if (t.doneOn == today) doneToday++; continue; }
        if (t.due && t.due < today) overdue++;
        else if (t.due == today) dueToday++;
        else if (t.due) upcoming++;
    }

    g.setDepth(depth::kContent);
    g.text(date::formatLong(today).c_str(), 22, 28, 0.5f, kInkSoft);
    char head[64];
    const int open = dueToday + overdue;
    if (open == 0) snprintf(head, sizeof head, "All clear for today");
    else snprintf(head, sizeof head, "%d task%s for today", open, open == 1 ? "" : "s");
    g.text(head, 22, 46, 0.8f, kInk);

    // Stat chips
    struct Stat { const char* label; int n; u32 color; } stats[] = {
        {"overdue", overdue, kDanger}, {"upcoming", upcoming, hex(0x3E9BDC)}, {"done today", doneToday, kAccentTodo}};
    float x = 22;
    for (const Stat& s : stats) {
        char buf[32];
        snprintf(buf, sizeof buf, "%d %s", s.n, s.label);
        float w = g.textWidth(buf, 0.45f) + 18;
        g.roundRect(x, 78, w, 20, 10, fade(s.color, s.n ? 0.18f : 0.07f));
        g.text(buf, x + 9, 80, 0.45f, s.n ? lerp(s.color, kInk, 0.3f) : kInkSoft);
        x += w + 6;
    }

    // Selected task detail
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 108, 372, 124);
    g.setDepth(depth::kContent);
    const int sel = selectedTask();
    if (sel < 0) {
        g.text("Nothing here yet", 200, 150, 0.55f, kInkSoft, Align::Center);
        g.text("Press  or tap + New task", 200, 174, 0.45f, kInkSoft, Align::Center);
        return;
    }
    const Task& t = todos::all()[sel];
    detail_.follow(t.id);
    g.rect(14, 116, 4, 108, priorityColor(t.priority));
    // Title, details and notes scroll together with the Circle Pad.
    const float top = detail_.begin(g, 22, 112, 362, 116) + 4;
    float y = detail_.text(g, t.title, 30, top, 344, 0.65f, t.done ? kInkSoft : kInk);
    y = std::max(y + 4, top + 44);
    std::string meta = priorityName(t.priority);
    std::string due = dueLabel(t);
    if (!due.empty()) meta += "  ·  " + due;
    g.text(meta.c_str(), 30, y, 0.45f, t.due && t.due < today && !t.done ? kDanger : kInkSoft);
    y += 20;
    if (!t.notes.empty()) y = detail_.text(g, t.notes, 30, y, 344, 0.45f, kInkSoft);
    detail_.end(g, y + 4);
    if (flash_ > 0) g.text("Nice work!", 372, 116, 0.5f, fade(kAccentTodo, flash_ / 0.6f), Align::Right);
}

void TodoScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    drawSegmented(g, kTabX, kTabY, kTabW, kTabH, kTabs, 4, tab_, kAccentTodo);

    if (rows_.empty()) {
        static const char* const kEmpty[] = {"Nothing due today", "Nothing coming up", "No someday tasks", "Nothing done yet"};
        drawEmptyState(g, 160, kListY + kListH * 0.5f, kEmpty[tab_], tab_ < 3 ? "Tap + New task to add one" : nullptr);
    } else {
        const int pressed = list_.pressedRow();
        list_.draw(g, [&](Gfx& g, int i, float x, float y, float w, float h, bool sel) {
            const Task& t = todos::all()[rows_[i]];
            g.roundRect(x + 2, y + 2, w - 10, h - 4, 10,
                        sel ? ui(hex(0xFFFFFF, 0xF0)) : (i == pressed ? ui(hex(0xFFFFFF, 0xC0)) : ui(hex(0xFFFFFF, 0x90))));
            g.roundRect(x + 2, y + 6, 3, h - 12, 1.5f, priorityColor(t.priority));
            drawCheckbox(g, x + 12, y + (h - 22) * 0.5f, 22, t.done, kAccentTodo);
            const std::string due = dueLabel(t);
            const float ty = due.empty() ? y + (h - g.lineHeight(0.52f)) * 0.5f : y + 3;
            // Text stays inside the row card (which ends at x + w - 8).
            const float textW = w - 8 - kCheckW - 8;
            const float tw = g.textFit(t.title.c_str(), x + kCheckW, ty, textW, 0.52f, t.done ? kInkSoft : kInk);
            if (t.done) g.rect(x + kCheckW, ty + g.lineHeight(0.52f) * 0.5f, tw, 1.2f, kInkSoft);
            if (!due.empty())
                g.textFit(due.c_str(), x + kCheckW, y + 21, textW, 0.4f, (!t.done && t.due < date::today()) ? kDanger : kInkSoft);
        });
    }
    drawButton(g, kAddX, kAddY, kAddW, kAddH, "+  New task", held_ == 0, kAccentTodo);
}

// ============================================================ TaskEditScene

namespace {
constexpr float kFieldX = 8, kFieldW = 304;
constexpr float kTitleY = 6, kTitleH = 40;
constexpr float kPrioY = 66, kPrioH = 28;
constexpr float kDueY = 116, kDueH = 28;
constexpr float kNotesY = 152, kNotesH = 40;
constexpr float kBtnY = 202, kBtnH = 32;
const char* const kDueChips[] = {"None", "Today", "Tomorrow", "Pick..."};
}

TaskEditScene::TaskEditScene(int taskId) : id_(taskId) {}

void TaskEditScene::update(App& app, const Input& in, float dt)
{
    notes_.update(dt);
    Task* t = todos::find(id_);
    if (!t) { app.pop(); return; }

    held_ = -1;
    if (in.holdingIn(kFieldX, kTitleY, kFieldW, kTitleH)) held_ = 0;
    if (in.holdingIn(kFieldX, kNotesY, kFieldW, kNotesH)) held_ = 1;
    if (in.holdingIn(8, kBtnY, 96, kBtnH)) held_ = 2;
    if (in.holdingIn(216, kBtnY, 96, kBtnH)) held_ = 3;

    if (in.tappedIn(kFieldX, kTitleY, kFieldW, kTitleH)) {
        const int id = id_;
        sound::play(Sfx::Open);
        app.push(std::make_unique<TextEditScene>("Task", t->title, TextEditScene::SingleLine, 80,
            [id](App&, bool saved, const std::string& text) {
                if (Task* x = todos::find(id); x && saved && !text.empty()) { x->title = text; todos::save(); }
            }));
        return;
    }
    if (in.pressed(KEY_X) || in.tappedIn(kFieldX, kNotesY, kFieldW, kNotesH)) {
        const int id = id_;
        sound::play(Sfx::Open);
        app.push(std::make_unique<TextEditScene>("Notes", t->notes, TextEditScene::MultiLine, 1000,
            [id](App&, bool saved, const std::string& text) {
                if (Task* x = todos::find(id); x && saved) { x->notes = text; todos::save(); }
            }));
        return;
    }
    for (int p = 1; p <= 5; p++) {
        float x = kFieldX + (p - 1) * (kFieldW / 5);
        if (in.tappedIn(x, kPrioY, kFieldW / 5 - 4, kPrioH)) {
            t->priority = p;
            todos::save();
            sound::play(Sfx::Toggle);
        }
    }
    const int prio = t->priority;
    if (in.pressed(KEY_L)) t->priority = std::max(1, t->priority - 1);
    if (in.pressed(KEY_R)) t->priority = std::min(5, t->priority + 1);
    if (t->priority != prio) { todos::save(); sound::play(Sfx::Toggle); }

    for (int c = 0; c < 4; c++) {
        float x = kFieldX + c * (kFieldW / 4);
        if (!in.tappedIn(x, kDueY, kFieldW / 4 - 4, kDueH)) continue;
        sound::play(Sfx::Toggle);
        if (c == 0) t->due = 0;
        else if (c == 1) t->due = date::today();
        else if (c == 2) t->due = date::addDays(date::today(), 1);
        else {
            const int id = id_;
            app.push(std::make_unique<DatePickerScene>("Due date", t->due, true, [id](App&, int d) {
                if (Task* x = todos::find(id); x && d >= 0) { x->due = d; todos::save(); }
            }));
            return;
        }
        todos::save();
    }

    if (in.tappedIn(8, kBtnY, 96, kBtnH) || in.pressed(KEY_Y)) {
        const int id = id_;
        sound::play(Sfx::Open);
        app.push(std::make_unique<DialogScene>("Delete task?", "\"" + t->title + "\" will be removed.",
            "Delete", "Cancel", [id](App& a, bool ok) {
                if (!ok) return;
                auto& v = todos::all();
                v.erase(std::remove_if(v.begin(), v.end(), [id](const Task& x) { return x.id == id; }), v.end());
                todos::save();
                a.pop();
            }, true));
        return;
    }
    if (in.pressed(KEY_A | KEY_B) || in.tappedIn(216, kBtnY, 96, kBtnH)) {
        sound::play(Sfx::Close);
        app.pop();
    }
}

void TaskEditScene::drawTop(Gfx& g)
{
    const Task* t = todos::find(id_);
    if (!t) return;
    g.setDepth(depth::kPanel);
    drawPanel(g, 20, 30, 360, 196);
    g.setDepth(depth::kContent);
    g.rect(20, 40, 4, 176, priorityColor(t->priority));
    // A long title gets smaller rather than running into the line below.
    const float titleScale = g.textWidth(t->title.c_str(), 0.75f) <= 2 * 320 ? 0.75f : 0.55f;
    g.clip(30, 36, 350, 62);
    g.textWrapped(t->title.c_str(), 38, 40, titleScale, kInk, 330);
    g.unclip();
    std::string meta = std::string(priorityName(t->priority)) + " priority";
    if (t->due) meta += "  ·  due " + date::formatShort(t->due);
    g.text(meta.c_str(), 38, 100, 0.5f, kInkSoft);
    const float y = notes_.begin(g, 30, 122, 346, 80) + 4;
    notes_.end(g, notes_.text(g, t->notes.empty() ? std::string("No notes") : t->notes, 38, y, 330, 0.48f,
                              t->notes.empty() ? fade(kInkSoft, 0.6f) : kInk) + 4);
    g.text("\uE001 Done   \uE002 Notes   \uE003 Delete   \uE004\uE005 Priority", 200, 206, 0.4f, kInkSoft, Align::Center);
}

void TaskEditScene::drawBottom(Gfx& g)
{
    const Task* t = todos::find(id_);
    if (!t) return;

    auto field = [&](float y, float h, const char* label, const std::string& value, bool held) {
        focus::add(kFieldX, y, kFieldW, h);
        g.roundRect(kFieldX, y, kFieldW, h, 10, held ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xE8)));
        g.text(label, kFieldX + 10, y + 3, 0.4f, kInkSoft);
        std::string v = value.empty() ? "Tap to add" : value;
        size_t nl = v.find('\n');
        if (nl != std::string::npos) v = v.substr(0, nl) + " ...";
        g.clip(kFieldX + 10, y, kFieldW - 20, h);
        g.text(v.c_str(), kFieldX + 10, y + 17, 0.52f, value.empty() ? fade(kInkSoft, 0.7f) : kInk);
        g.unclip();
    };
    field(kTitleY, kTitleH, "TASK", t->title, held_ == 0);

    g.text("PRIORITY", kFieldX + 4, kPrioY - 16, 0.4f, kInkSoft);
    for (int p = 1; p <= 5; p++) {
        float x = kFieldX + (p - 1) * (kFieldW / 5);
        char n[4];
        snprintf(n, sizeof n, "%d", p);
        drawChip(g, x, kPrioY, kFieldW / 5 - 4, kPrioH, n, t->priority == p, false, priorityColor(p));
    }

    g.text("DUE", kFieldX + 4, kDueY - 16, 0.4f, kInkSoft);
    int active = !t->due ? 0 : t->due == date::today() ? 1 : t->due == date::addDays(date::today(), 1) ? 2 : 3;
    for (int c = 0; c < 4; c++) {
        float x = kFieldX + c * (kFieldW / 4);
        std::string label = (c == 3 && active == 3) ? date::formatShort(t->due).substr(5) : kDueChips[c];
        drawChip(g, x, kDueY, kFieldW / 4 - 4, kDueH, label.c_str(), active == c, false, kAccentTodo);
    }

    field(kNotesY, kNotesH, "NOTES", t->notes, held_ == 1);
    drawButton(g, 8, kBtnY, 96, kBtnH, "Delete", held_ == 2, kDanger);
    drawButton(g, 216, kBtnY, 96, kBtnH, "Done", held_ == 3, kAccentTodo);
}
