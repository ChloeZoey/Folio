#include "apps/NotesScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cstdio>
#include <memory>

#include "apps/DataStores.hpp"
#include "apps/ScribbleScene.hpp"
#include "core/PrivateStore.hpp"
#include "core/Storage.hpp"
#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/Date.hpp"
#include "core/Settings.hpp"
#include "core/Sound.hpp"
#include "apps/BeamScene.hpp"
#include "qr/QrShare.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "scenes/DialogScene.hpp"
#include "scenes/TextEditScene.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {
const u32 kAccentNotes = hex(0xE09A0E);
constexpr float kCatY = 6, kCatH = 26;
constexpr float kListY = 38, kListH = 160;   // four 40 px rows
// Top screen: the paper, and the button prompts under it.
constexpr float kPaperY = 28, kPaperH = 190, kPromptY = 222;
constexpr float kNewX = 8, kNewW = 198, kScribX = 212, kScribW = 100, kBtnY = 204, kBtnH = 30;

std::string when(long long ms)
{
    if (!ms) return "";
    const LocalTime t = rtc::fromMs(ms);
    char buf[32];
    if (rtc::dayStart((s64)rtc::nowMs()) == rtc::dayStart(ms)) rtc::formatTime(buf, sizeof buf, t, settings().use24h);
    else snprintf(buf, sizeof buf, "%s %d", date::monthShort(t.month + 1), t.day);
    return buf;
}

void drawPin(Gfx& g, float cx, float cy, u32 color)
{
    g.circle(cx, cy - 3, 4, color);
    g.tri(cx - 4, cy - 1, cx + 4, cy - 1, cx, cy + 6, color);
}
} // namespace

NotesScene::NotesScene()
{
    list_.setBounds(6, kListY, 308, kListH);
    list_.setRowHeight(40);
    list_.setSelectFirst(true);
    list_.setDpadOnly(true);
    refresh();
}

void NotesScene::refresh()
{
    rows_.clear();
    auto& all = notes::all();
    for (int i = 0; i < (int)all.size(); i++)
        if (category_ < 0 || all[i].category == category_) rows_.push_back(i);
    list_.setCount((int)rows_.size());
}

int NotesScene::selectedNote() const
{
    if (rows_.empty()) return -1;
    return rows_[std::min(list_.selected(), (int)rows_.size() - 1)];
}

void NotesScene::openNote(App& app, int noteId)
{
    Note* n = notes::find(noteId);
    if (!n) return;
    sound::play(Sfx::Open);
    if (n->scribble) {
        app.push(std::make_unique<ScribbleScene>(noteId, false));
        return;
    }
    app.push(std::make_unique<TextEditScene>(
        notes::categories()[n->category], n->body, TextEditScene::MultiLine, 4000,
        [noteId](App&, bool saved, const std::string& text) {
            Note* x = notes::find(noteId);
            if (!x || !saved) return;
            if (text.find_first_not_of(" \n") == std::string::npos) {   // emptied: delete
                auto& v = notes::all();
                v.erase(std::remove_if(v.begin(), v.end(), [noteId](const Note& y) { return y.id == noteId; }), v.end());
            } else if (text != x->body) {
                x->body = text;
                x->modified = (long long)rtc::nowMs();
            }
            notes::save();
        }));
}

void NotesScene::newTextNote(App& app)
{
    const int category = category_ < 0 ? 0 : category_;
    sound::play(Sfx::Open);
    app.push(std::make_unique<TextEditScene>(
        "New note", "", TextEditScene::MultiLine, 4000,
        [this, category](App&, bool saved, const std::string& text) {
            if (!saved || text.find_first_not_of(" \n") == std::string::npos) return;
            Note n;
            n.id = notes::newId();
            n.body = text;
            n.category = category;
            n.modified = (long long)rtc::nowMs();
            notes::all().push_back(n);
            notes::save();
            refresh();
            list_.setSelected(0);
        }));
}

void NotesScene::newScribble(App& app)
{
    Note n;
    n.id = notes::newId();
    n.scribble = true;
    n.category = category_ < 0 ? 0 : category_;
    n.modified = (long long)rtc::nowMs();
    notes::all().push_back(n);
    sound::play(Sfx::Open);
    app.push(std::make_unique<ScribbleScene>(n.id, true));
}

void NotesScene::options(App& app, int noteId)
{
    Note* n = notes::find(noteId);
    if (!n) return;
    std::vector<std::string> opts = {n->pinned ? "Unpin" : "Pin to top"};
    const auto& cats = notes::categories();
    for (size_t c = 0; c < cats.size(); c++)
        if ((int)c != n->category) opts.push_back("Move to " + cats[c]);
    const bool beamable = !n->scribble;   // ink isn't beamed
    if (beamable) opts.push_back("Beam\u2026");
    if (beamable) opts.push_back("Show as QR code");   // a scribble has no text to show
    opts.push_back("!Delete note");

    const int current = n->category;
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>(n->title(), opts, [this, noteId, current, opts](App& a, int choice) {
        Note* x = notes::find(noteId);
        if (!x || choice < 0) return;
        if (choice == 0) {
            x->pinned = !x->pinned;
        } else if (opts[choice] == "Show as QR code") {
            qrshare::show(a, qrshare::fromNote(*x));
            return;
        } else if (opts[choice] == "Beam\u2026") {
            beam::Item it;
            it.kind = beam::Kind::Note;
            it.note = *x;
            beamui::sendSheet(a, it);
            return;
        } else if (choice == (int)opts.size() - 1) {
            a.push(std::make_unique<DialogScene>("Delete note?", "\"" + x->title() + "\" will be removed.",
                "Delete", "Cancel", [this, noteId](App&, bool ok) {
                    if (!ok) return;
                    storage::removeFile(storage::path(datastores::scribbleFile(noteId)));
                    auto& v = notes::all();
                    v.erase(std::remove_if(v.begin(), v.end(), [noteId](const Note& y) { return y.id == noteId; }), v.end());
                    notes::save();
                    refresh();
                }, true));
            return;
        } else {
            // Options 1..n map to the categories other than the current one.
            int k = choice - 1;
            for (int c = 0; c < (int)notes::categories().size(); c++) {
                if (c == current) continue;
                if (k-- == 0) { x->category = c; break; }
            }
        }
        notes::save();
        refresh();
    }));
}

void NotesScene::update(App& app, const Input& in, float dt)
{
    const bool backTap = back_.update(in);
    const int nCats = (int)notes::categories().size() + 1;
    int hit = segmentedHit(in, kBackRight, kCatY, 314 - kBackRight, kCatH, nCats);
    if (in.pressed(KEY_L)) hit = (category_ + 1 + nCats - 1) % nCats;
    if (in.pressed(KEY_R)) hit = (category_ + 1 + 1) % nCats;
    if (hit >= 0 && hit - 1 != category_) {
        category_ = hit - 1;
        list_.setSelected(0);
        refresh();
        sound::play(Sfx::Toggle);
    }

    int picked = list_.update(in, dt);
    body_.update(dt);
    if (picked >= 0 && picked < (int)rows_.size()) {
        openNote(app, notes::all()[rows_[picked]].id);
        return;
    }
    if (list_.longPressed() >= 0 && list_.longPressed() < (int)rows_.size()) {
        options(app, notes::all()[rows_[list_.longPressed()]].id);
        return;
    }
    held_ = in.holdingIn(kNewX, kBtnY, kNewW, kBtnH) ? 0 : in.holdingIn(kScribX, kBtnY, kScribW, kBtnH) ? 1 : -1;
    if (in.pressed(KEY_X) || in.tappedIn(kNewX, kBtnY, kNewW, kBtnH)) newTextNote(app);
    else if (in.pressed(KEY_SELECT) || in.tappedIn(kScribX, kBtnY, kScribW, kBtnH)) newScribble(app);
    else if (in.pressed(KEY_Y) && selectedNote() >= 0) options(app, notes::all()[selectedNote()].id);
    else if ((in.pressed(KEY_B) || backTap)) {
        sound::play(Sfx::Close);
        app.pop();
    }
}

void NotesScene::drawTop(Gfx& g)
{
    const int sel = selectedNote();
    g.setDepth(depth::kPanel);
    // Paper-like page
    g.roundRect(20, kPaperY + 2, 360, kPaperH, 6, kShadow);
    g.roundRectV(20, kPaperY, 360, kPaperH, 6, ui(hex(0xFFFDF4)), ui(hex(0xFBF6E4)));
    for (float y = 76; y < kPaperY + kPaperH - 4; y += 18) g.rect(30, y, 340, 1, hex(0xE0B040, 0x30));
    g.rect(52, kPaperY + 4, 1, kPaperH - 8, hex(0xE5484D, 0x40));
    g.setDepth(depth::kContent);
    // Button prompts (SELECT has no symbol in the system font).
    {
        float px = 24;
        px += drawPrompt(g, px, kPromptY, "\uE002", "New note", kInkSoft, 0.4f) + 12;
        px += drawPrompt(g, px, kPromptY, "SELECT", "Scribble", kInkSoft, 0.4f) + 12;
        if (sel >= 0) px += drawPrompt(g, px, kPromptY, "\uE003", "Options", kInkSoft, 0.4f) + 12;
        drawPrompt(g, px, kPromptY, "\uE004\uE005", "Category", kInkSoft, 0.4f);
    }
    if (sel < 0) {
        g.text("No notes here", 200, 110, 0.65f, kInkSoft, Align::Center);
        g.text("Press  to write one", 200, 140, 0.45f, kInkSoft, Align::Center);
        return;
    }
    const Note& n = notes::all()[sel];
    body_.follow(n.id);
    g.textFit(n.title().c_str(), 62, 38, 306, 0.75f, kInk);
    std::string meta = notes::categories()[n.category] + "  ·  " + when(n.modified);
    if (n.pinned) meta = "Pinned  ·  " + meta;
    g.text(meta.c_str(), 62, 60, 0.4f, kInkSoft);
    if (n.scribble) {
        if (previewId_ != n.id) {
            previewId_ = n.id;
            preview_.clear();
            previewBg_ = ScribbleScene::Paper;
            std::string data;
            if (secure::read(datastores::scribbleFile(n.id), data) == secure::Read::Ok) ScribbleScene::decode(data, preview_, &previewBg_);
        }
        // The 320x200 canvas at 3/4 size, thinned out so a dense page stays
        // within the per-frame draw budget.
        constexpr float k = 0.7f, ox = 200 - 160 * k, oy = 76;
        size_t total = 0;
        for (const auto& st : preview_) total += st.pts.size();
        const size_t step = std::max<size_t>(1, total / 1200 + 1);
        g.roundRect(ox - 1, oy - 1, 320 * k + 2, 200 * k + 2, 4, hex(0xE0B040, 0x40));
        ScribbleScene::drawPage(g, ox, oy, k, previewBg_);
        g.clip(ox, oy, 320 * k, 200 * k);
        for (const auto& st : preview_) {
            if (st.pts.empty()) continue;
            const u32 c = ScribbleScene::inkOn(st.color, previewBg_);
            const float w = std::max(1.2f, st.width * k);
            if (st.pts.size() == 1) { g.circle(ox + st.pts[0].x * k, oy + st.pts[0].y * k, w * 0.5f, c); continue; }
            size_t prev = 0;
            for (size_t i = step; ; i += step) {
                if (i >= st.pts.size()) i = st.pts.size() - 1;
                g.line(ox + st.pts[prev].x * k, oy + st.pts[prev].y * k, ox + st.pts[i].x * k, oy + st.pts[i].y * k, w, c);
                if (w > 2) g.circle(ox + st.pts[i].x * k, oy + st.pts[i].y * k, w * 0.5f, c);
                prev = i;
                if (i == st.pts.size() - 1) break;
            }
        }
        g.unclip();
        if (preview_.empty())
            g.text("Empty scribble", 200, oy + 100 * k - 8, 0.45f, ScribbleScene::bgDark(previewBg_) ? hex(0xFFFFFF, 0x90) : kInkSoft, Align::Center);
        return;
    }
    float y = body_.begin(g, 56, 76, 320, kPaperY + kPaperH - 80) + 2;
    size_t nl = n.body.find('\n');
    if (nl != std::string::npos) y = body_.text(g, n.body.substr(nl + 1), 62, y, 304, 0.52f, kInk);
    body_.end(g, y + 4);
}

void NotesScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    std::vector<const char*> labels = {"All"};
    for (const auto& c : notes::categories()) labels.push_back(c.c_str());
    drawSegmented(g, kBackRight, kCatY, 314 - kBackRight, kCatH, labels.data(), (int)labels.size(), category_ + 1, kAccentNotes);

    if (rows_.empty()) {
        drawEmptyState(g, 160, kListY + kListH * 0.5f, "No notes", "Tap + New note to write one");
    } else {
        const int pressed = list_.pressedRow();
        list_.draw(g, [&](Gfx& g, int i, float x, float y, float w, float h, bool sel) {
            const Note& n = notes::all()[rows_[i]];
            const u32 bg = sel ? ui(hex(0xFFFDF4)) : (i == pressed ? ui(hex(0xFFFFFF, 0xC0)) : ui(hex(0xFFFFFF, 0x90)));
            g.roundRect(x + 2, y + 2, w - 10, h - 4, 10, bg);
            if (sel) g.roundRect(x + 2, y + 2, 4, h - 4, 2, kAccentNotes);
            float tx = x + 12;
            if (n.pinned) { drawPin(g, tx + 4, y + 12, kAccentNotes); tx += 14; }
            if (n.scribble) { drawIcon(g, IconId::Notes, tx + 6, y + 12, 14, kAccentNotes, withAlpha(bg, 0xFF)); tx += 16; }
            g.clip(x, y, w - 70, h);
            g.text(n.title().c_str(), tx, y + 3, 0.52f, kInk);
            g.text(n.preview().c_str(), x + 12, y + 21, 0.4f, kInkSoft);
            g.unclip();
            g.text(when(n.modified).c_str(), x + w - 16, y + 5, 0.4f, kInkSoft, Align::Right);
        });
    }
    drawButton(g, kNewX, kBtnY, kNewW, kBtnH, "+  New note", held_ == 0, kAccentNotes);
    drawChip(g, kScribX, kBtnY, kScribW, kBtnH, "Scribble", false, held_ == 1, kAccentNotes);
}
