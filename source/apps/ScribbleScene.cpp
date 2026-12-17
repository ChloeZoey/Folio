#include "apps/ScribbleScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>

#include "apps/DataStores.hpp"
#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/PrivateStore.hpp"
#include "core/Storage.hpp"
#include "core/Sound.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "scenes/DialogScene.hpp"
#include "scenes/TextEditScene.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {
constexpr float kCanvasW = 320, kCanvasH = 200;
constexpr float kBarY = 204, kBarH = 32;
constexpr int kSegmentsPerFrame = 500;   // keeps a full repaint under the draw-object budget
const u32 kInks[] = {hex(0x1E2A36), hex(0x2B72D2), hex(0xDB4343), hex(0x23A257), hex(0xF0761C)};
// The same inks as drawn on dark pages: lighter, so they keep their contrast.
const u32 kInksDark[] = {hex(0xECEFF3), hex(0x6FAEF7), hex(0xFF7A7A), hex(0x5AD68C), hex(0xFFA552)};
constexpr int kInkCount = 5;
const uint8_t kWidths[] = {2, 4, 8};

struct PageStyle { const char* name; u32 color; bool dark; };
const PageStyle kPages[] = {
    {"Paper", hex(0xFFFDF4), false},
    {"White", hex(0xFFFFFF), false},
    {"Grid", hex(0xFCFDFF), false},
    {"Blackboard", hex(0x2A3B34), true},
    {"Night", hex(0x14171C), true},
};

// Toolbar layout: 5 ink swatches, size, page (menu), eraser, undo, done
constexpr float kSwX = 4, kSwW = 23;
constexpr float kSizeX = 122, kSizeW = 30;
constexpr float kPageX = 155, kPageW = 30;
constexpr float kEraseX = 188, kEraseW = 44;
constexpr float kUndoX = 235, kUndoW = 42;
constexpr float kDoneX = 280, kDoneW = 36;

void put16(std::string& s, uint16_t v) { s += (char)(v & 0xFF); s += (char)(v >> 8); }
void put32(std::string& s, uint32_t v) { put16(s, v & 0xFFFF); put16(s, v >> 16); }
} // namespace

const char* ScribbleScene::bgName(int bg) { return kPages[bg >= 0 && bg < BgCount ? bg : Paper].name; }
bool ScribbleScene::bgDark(int bg) { return kPages[bg >= 0 && bg < BgCount ? bg : Paper].dark; }
uint32_t ScribbleScene::bgColor(int bg) { return kPages[bg >= 0 && bg < BgCount ? bg : Paper].color; }

uint32_t ScribbleScene::inkOn(uint32_t color, int bg)
{
    if (!bgDark(bg)) return color;
    for (int i = 0; i < kInkCount; i++)
        if (color == kInks[i]) return kInksDark[i];
    return color;
}

void ScribbleScene::drawPage(Gfx& g, float x, float y, float k, int bg)
{
    g.rect(x, y, kCanvasW * k, kCanvasH * k, bgColor(bg));
    if (bg == Paper) {
        for (float ly = 24; ly < kCanvasH; ly += 22) g.rect(x + 8 * k, y + ly * k, (kCanvasW - 16) * k, 1, hex(0xE0B040, 0x28));
    } else if (bg == Grid) {
        const u32 c = hex(0x4F8FD0, 0x2C);
        for (float gx = 20; gx < kCanvasW; gx += 20) g.rect(x + gx * k, y, 1, kCanvasH * k, c);
        for (float gy = 20; gy < kCanvasH; gy += 20) g.rect(x, y + gy * k, kCanvasW * k, 1, c);
    }
}

std::string ScribbleScene::encode(const std::vector<Stroke>& strokes, int background)
{
    std::string s = "SCB2";
    s += (char)(uint8_t)background;
    put16(s, (uint16_t)strokes.size());
    for (const Stroke& st : strokes) {
        put32(s, st.color);
        s += (char)st.width;
        put16(s, (uint16_t)st.pts.size());
        for (const Pt& p : st.pts) { put16(s, (uint16_t)p.x); put16(s, (uint16_t)p.y); }
    }
    return s;
}

bool ScribbleScene::decode(const std::string& d, std::vector<Stroke>& strokes, int* background)
{
    strokes.clear();
    if (background) *background = Paper;
    size_t i = 0;
    auto need = [&](size_t n) { return i + n <= d.size(); };
    auto get16 = [&]() { uint16_t v = (uint8_t)d[i] | (uint16_t)((uint8_t)d[i + 1] << 8); i += 2; return v; };
    if (!need(6)) return false;
    i = 4;
    if (d.compare(0, 4, "SCB2") == 0) {
        if (!need(3)) return false;
        const int bg = (uint8_t)d[i++];
        if (background) *background = bg < BgCount ? bg : Paper;
    } else if (d.compare(0, 4, "SCB1") != 0) {   // SCB1: no background byte, so Paper
        return false;
    }
    const int count = get16();
    for (int k = 0; k < count; k++) {
        if (!need(7)) return false;
        Stroke st;
        st.color = get16();
        st.color |= (uint32_t)get16() << 16;
        st.width = (uint8_t)d[i++];
        const int n = get16();
        if (!need((size_t)n * 4)) return false;
        for (int p = 0; p < n; p++) {
            Pt pt;
            pt.x = (int16_t)get16();
            pt.y = (int16_t)get16();
            st.pts.push_back(pt);
        }
        strokes.push_back(std::move(st));
    }
    return true;
}

ScribbleScene::ScribbleScene(int noteId, bool isNew) : id_(noteId), isNew_(isNew)
{
    C3D_TexInitVRAM(&tex_, 512, 256, GPU_RGBA8);
    target_ = C3D_RenderTargetCreateFromTex(&tex_, GPU_TEXFACE_2D, 0, -1);
    sub_ = {(u16)kCanvasW, (u16)kCanvasH, 0.0f, 1.0f, kCanvasW / 512.0f, 1.0f - kCanvasH / 256.0f};
    img_ = {&tex_, &sub_};

    // New pages follow the app's light/dark look; saved ones keep their own.
    bg_ = g_dark ? Night : Paper;
    std::string data;
    if (!isNew_ && secure::read(datastores::scribbleFile(id_), data) == secure::Read::Ok) decode(data, strokes_, &bg_);
}

void ScribbleScene::setBackground(int bg)
{
    if (bg < 0 || bg >= BgCount || bg == bg_) return;
    bg_ = bg;
    dirty_ = true;
    redrawAll();   // ink colors depend on the page
}

void ScribbleScene::pickBackground(App& app)
{
    // The page backgrounds, then the title and clearing (touch twins of X and SELECT).
    std::vector<std::string> opts;
    for (int i = 0; i < BgCount; i++) opts.push_back(i == bg_ ? std::string(bgName(i)) + "  (current)" : bgName(i));
    const Note* n = notes::find(id_);
    opts.push_back(n && !n->body.empty() ? "Rename..." : "Add a title...");
    if (!strokes_.empty()) opts.push_back("!Clear page");
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>("Page", opts, [this](App& a, int choice) {
        if (choice >= 0 && choice < BgCount) setBackground(choice);
        else if (choice == BgCount) editTitle(a);
        else if (choice == BgCount + 1) confirmClear(a);
    }));
}

void ScribbleScene::editTitle(App& app)
{
    const int id = id_;
    Note* n = notes::find(id_);
    sound::play(Sfx::Open);
    app.push(std::make_unique<TextEditScene>("Scribble title", n ? n->body : "", TextEditScene::SingleLine, 60,
        [id](App&, bool saved, const std::string& text) {
            if (Note* x = notes::find(id); x && saved) { x->body = text; notes::save(); }
        }));
}

void ScribbleScene::confirmClear(App& app)
{
    if (strokes_.empty()) return;
    sound::play(Sfx::Open);
    app.push(std::make_unique<DialogScene>("Clear the page?", "Every stroke on this scribble will be erased.",
        "Clear", "Cancel", [this](App&, bool ok) {
            if (!ok) return;
            strokes_.clear();
            dirty_ = true;
            redrawAll();
        }, true));
}

ScribbleScene::~ScribbleScene()
{
    if (target_) C3D_RenderTargetDelete(target_);
    C3D_TexDelete(&tex_);
}

void ScribbleScene::eraseAt(float x, float y)
{
    const size_t before = strokes_.size();
    strokes_.erase(std::remove_if(strokes_.begin(), strokes_.end(), [&](const Stroke& st) {
        for (const Pt& p : st.pts) {
            const float dx = p.x - x, dy = p.y - y;
            if (dx * dx + dy * dy < 81) return true;
        }
        return false;
    }), strokes_.end());
    if (strokes_.size() != before) { dirty_ = true; redrawAll(); }
}

void ScribbleScene::close(App& app)
{
    Note* n = notes::find(id_);
    if (n) {
        if (strokes_.empty() && n->body.empty()) {
            // Nothing drawn: don't keep an empty note around.
            const int id = id_;
            auto& v = notes::all();
            v.erase(std::remove_if(v.begin(), v.end(), [id](const Note& x) { return x.id == id; }), v.end());
            storage::removeFile(storage::path(datastores::scribbleFile(id)));
            notes::save();
        } else if (dirty_ || isNew_) {
            if (!secure::write(datastores::scribbleFile(id_), encode(strokes_, bg_))) app.toast("Couldn't save the scribble");
            n->modified = (long long)rtc::nowMs();
            notes::save();
        }
    }
    sound::play(Sfx::Close);
    app.pop();
}

void ScribbleScene::update(App& app, const Input& in, float)
{
    // Drawing
    if (in.touchDown && in.y < kCanvasH) {
        drawing_ = true;
        if (!eraser_) strokes_.push_back({kInks[color_], kWidths[size_], {{(int16_t)in.x, (int16_t)in.y}}});
    }
    if (drawing_ && in.touching) {
        const float y = std::min<float>(in.y, kCanvasH - 1);
        if (eraser_) eraseAt(in.x, y);
        else {
            Pt& last = strokes_.back().pts.back();
            const float dx = in.x - last.x, dy = y - last.y;
            if (dx * dx + dy * dy >= 4 && strokes_.back().pts.size() < 4000)
                strokes_.back().pts.push_back({(int16_t)in.x, (int16_t)y});
        }
        dirty_ = true;
    }
    if (drawing_ && !in.touching) drawing_ = false;
    if (drawing_) return;

    // Toolbar
    held_ = -1;
    for (int i = 0; i < kInkCount; i++) {
        if (in.tappedIn(kSwX + i * kSwW, kBarY, kSwW - 2, kBarH)) { color_ = i; eraser_ = false; sound::play(Sfx::Tap); }
    }
    if (in.tappedIn(kSizeX, kBarY, kSizeW, kBarH) || in.pressed(KEY_L)) { size_ = (size_ + 1) % 3; sound::play(Sfx::Tap); }
    if (in.tappedIn(kEraseX, kBarY, kEraseW, kBarH) || in.pressed(KEY_R)) { eraser_ = !eraser_; sound::play(Sfx::Toggle); }
    if (in.holdingIn(kUndoX, kBarY, kUndoW, kBarH)) held_ = 0;
    if (in.holdingIn(kPageX, kBarY, kPageW, kBarH)) held_ = 1;
    if (in.holdingIn(kDoneX, kBarY, kDoneW, kBarH)) held_ = 2;
    if (in.tappedIn(kPageX, kBarY, kPageW, kBarH)) { pickBackground(app); return; }
    if (in.pressed(KEY_UP | KEY_DOWN)) {
        setBackground((bg_ + (in.pressed(KEY_UP) ? BgCount - 1 : 1)) % BgCount);
        app.toast((std::string("Page: ") + bgName(bg_)).c_str());
        sound::play(Sfx::Tap);
    }
    if ((in.tappedIn(kUndoX, kBarY, kUndoW, kBarH) || in.repeated(KEY_Y)) && !strokes_.empty()) {
        strokes_.pop_back();
        dirty_ = true;
        redrawAll();
        sound::play(Sfx::Tap);
    }
    if (in.pressed(KEY_LEFT | KEY_RIGHT)) {
        color_ = (color_ + (in.pressed(KEY_LEFT) ? kInkCount - 1 : 1)) % kInkCount;
        eraser_ = false;
        sound::play(Sfx::Tap);
    }

    if (in.pressed(KEY_X)) { editTitle(app); return; }
    if (in.pressed(KEY_SELECT) && !strokes_.empty()) { confirmClear(app); return; }
    if (in.pressed(KEY_B | KEY_A) || in.tappedIn(kDoneX, kBarY, kDoneW, kBarH)) close(app);
}

void ScribbleScene::drawOffscreen(Gfx& g)
{
    if (!target_) return;
    if (needClear_) {
        C2D_TargetClear(target_, 0);
        needClear_ = false;
        doneStroke_ = donePoint_ = 0;
    }
    // Nothing new to paint?
    if (doneStroke_ >= strokes_.size()) return;
    if (doneStroke_ == strokes_.size() - 1 && donePoint_ >= strokes_.back().pts.size()) return;

    g.beginOffscreen(target_);
    int budget = kSegmentsPerFrame;
    while (doneStroke_ < strokes_.size() && budget > 0) {
        const Stroke& st = strokes_[doneStroke_];
        const float r = st.width * 0.5f;
        const u32 ink = inkOn(st.color, bg_);
        while (donePoint_ < st.pts.size() && budget > 0) {
            const Pt& p = st.pts[donePoint_];
            if (donePoint_ > 0) {
                const Pt& q = st.pts[donePoint_ - 1];
                g.line(q.x, q.y, p.x, p.y, st.width, ink);
            }
            if (st.width > 2) g.circle(p.x, p.y, r, ink);
            else g.rect(p.x - r, p.y - r, st.width, st.width, ink);
            donePoint_++;
            budget--;
        }
        // The stroke being drawn stays "open" so new points continue it.
        if (donePoint_ >= st.pts.size() && doneStroke_ + 1 < strokes_.size()) {
            doneStroke_++;
            donePoint_ = 0;
        } else if (donePoint_ >= st.pts.size()) {
            break;
        }
    }
}

void ScribbleScene::drawTop(Gfx& g)
{
    g.setDepth(depth::kPanel);
    g.roundRect(38, 32, 324, 204, 6, kShadow);
    drawPage(g, 40, 30, 1, bg_);
    g.setDepth(depth::kContent);
    g.image(img_, 40, 30);
    const Note* n = notes::find(id_);
    if (n && !n->body.empty()) g.textFit(n->body.c_str(), 356, 34, 300, 0.45f, kInkSoft, Align::Right);
    else g.text(" Add a title", 356, 34, 0.4f, fade(kInkSoft, 0.7f), Align::Right);
}

void ScribbleScene::drawBottom(Gfx& g)
{
    drawPage(g, 0, 0, 1, bg_);
    g.image(img_, 0, 0);
    if (strokes_.empty() && !drawing_)
        g.text("Draw anywhere on this page", 160, 90, 0.5f,
               bgDark(bg_) ? hex(0xFFFFFF, 0x70) : fade(kInkSoft, 0.6f), Align::Center);

    g.rect(0, kCanvasH, 320, 240 - kCanvasH, ui(hex(0xEEF3F8)));
    for (int i = 0; i < kInkCount; i++) {
        const float cx = kSwX + i * kSwW + kSwW * 0.5f - 1, cy = kBarY + kBarH * 0.5f;
        const u32 ink = inkOn(kInks[i], bg_);
        if (i == color_ && !eraser_) g.circle(cx, cy, 12, fade(ink, 0.35f));
        g.circle(cx, cy, 10, fade(kInk, 0.3f));   // rim, so a light ink still shows on a light bar
        g.circle(cx, cy, 9, ink);
    }
    // Pen size preview, on the page color
    g.roundRect(kSizeX, kBarY + 1, kSizeW, kBarH, 10, kShadow);
    g.roundRect(kSizeX, kBarY, kSizeW, kBarH, 10, bgColor(bg_));
    g.circle(kSizeX + kSizeW * 0.5f, kBarY + kBarH * 0.5f, kWidths[size_] * 0.5f + 1,
             eraser_ ? kInkSoft : inkOn(kInks[color_], bg_));
    // Page picker: a little sheet in the page color
    drawChip(g, kPageX, kBarY, kPageW, kBarH, "", false, held_ == 1, kAccentDeep);
    {
        const float pw = 16, ph = 20, px = kPageX + (kPageW - pw) * 0.5f, py = kBarY + (kBarH - ph) * 0.5f;
        g.rect(px - 1, py - 1, pw + 2, ph + 2, fade(kInk, 0.45f));
        g.rect(px, py, pw, ph, bgColor(bg_));
        const u32 line = bgDark(bg_) ? hex(0xFFFFFF, 0x50) : hex(0x4F8FD0, 0x50);
        for (float ly = py + 5; ly < py + ph - 2; ly += 4) g.rect(px + 3, ly, pw - 6, 1, line);
    }
    drawChip(g, kEraseX, kBarY, kEraseW, kBarH, "Erase", eraser_, false, kAccentDeep);
    drawChip(g, kUndoX, kBarY, kUndoW, kBarH, "Undo", false, held_ == 0, kAccentDeep);
    drawIconChip(g, kDoneX, kBarY, kDoneW, kBarH, IconId::Check, true, held_ == 2, kAccentDeep);
}

void ScribbleScene::debugSeed()
{
    auto stroke = [&](int ink, int w, std::vector<Pt> pts) { strokes_.push_back({kInks[ink], (uint8_t)w, std::move(pts)}); };
    // An "F" in the top-left corner: shows if the canvas is ever flipped.
    stroke(2, 8, {{20, 20}, {20, 80}});
    stroke(2, 8, {{20, 20}, {60, 20}});
    stroke(2, 8, {{20, 48}, {48, 48}});
    // Wave along the bottom
    std::vector<Pt> wave;
    for (int x = 20; x <= 300; x += 3) wave.push_back({(int16_t)x, (int16_t)(170 + 14 * sinf(x * 0.05f))});
    stroke(1, 4, wave);
    // Spiral in the middle
    std::vector<Pt> sp;
    for (float a = 0; a < 18; a += 0.12f) sp.push_back({(int16_t)(180 + cosf(a) * a * 3.5f), (int16_t)(90 + sinf(a) * a * 3.5f)});
    stroke(0, 2, sp);
}
