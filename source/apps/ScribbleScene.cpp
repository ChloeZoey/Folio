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
constexpr int kInkCount = 5;
const uint8_t kWidths[] = {2, 4, 8};
const u32 kPaper = hex(0xFFFDF4);

// Toolbar layout: 5 ink swatches, size, eraser, undo
constexpr float kSwX = 6, kSwW = 28;
constexpr float kSizeX = 150, kSizeW = 40;
constexpr float kEraseX = 194, kEraseW = 58;
constexpr float kUndoX = 256, kUndoW = 58;

void put16(std::string& s, uint16_t v) { s += (char)(v & 0xFF); s += (char)(v >> 8); }
void put32(std::string& s, uint32_t v) { put16(s, v & 0xFFFF); put16(s, v >> 16); }
} // namespace

std::string ScribbleScene::encode(const std::vector<Stroke>& strokes)
{
    std::string s = "SCB1";
    put16(s, (uint16_t)strokes.size());
    for (const Stroke& st : strokes) {
        put32(s, st.color);
        s += (char)st.width;
        put16(s, (uint16_t)st.pts.size());
        for (const Pt& p : st.pts) { put16(s, (uint16_t)p.x); put16(s, (uint16_t)p.y); }
    }
    return s;
}

bool ScribbleScene::decode(const std::string& d, std::vector<Stroke>& strokes)
{
    strokes.clear();
    size_t i = 0;
    auto need = [&](size_t n) { return i + n <= d.size(); };
    auto get16 = [&]() { uint16_t v = (uint8_t)d[i] | (uint16_t)((uint8_t)d[i + 1] << 8); i += 2; return v; };
    if (!need(6) || d.compare(0, 4, "SCB1") != 0) return false;
    i = 4;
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

    std::string data;
    if (!isNew_ && secure::read(datastores::scribbleFile(id_), data) == secure::Read::Ok) decode(data, strokes_);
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
            if (!secure::write(datastores::scribbleFile(id_), encode(strokes_))) app.toast("Couldn't save the scribble");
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
    if ((in.tappedIn(kUndoX, kBarY, kUndoW, kBarH) || in.repeated(KEY_Y)) && !strokes_.empty()) {
        strokes_.pop_back();
        dirty_ = true;
        redrawAll();
        sound::play(Sfx::Tap);
    }
    if (in.pressed(KEY_LEFT)) color_ = (color_ + kInkCount - 1) % kInkCount;
    if (in.pressed(KEY_RIGHT)) color_ = (color_ + 1) % kInkCount;

    if (in.pressed(KEY_X)) {
        const int id = id_;
        Note* n = notes::find(id_);
        app.push(std::make_unique<TextEditScene>("Scribble title", n ? n->body : "", TextEditScene::SingleLine, 60,
            [id](App&, bool saved, const std::string& text) {
                if (Note* x = notes::find(id); x && saved) { x->body = text; notes::save(); }
            }));
        return;
    }
    if (in.pressed(KEY_SELECT) && !strokes_.empty()) {
        app.push(std::make_unique<DialogScene>("Clear the page?", "Every stroke on this scribble will be erased.",
            "Clear", "Cancel", [this](App&, bool ok) {
                if (!ok) return;
                strokes_.clear();
                dirty_ = true;
                redrawAll();
            }, true));
        return;
    }
    if (in.pressed(KEY_B | KEY_A)) close(app);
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
        while (donePoint_ < st.pts.size() && budget > 0) {
            const Pt& p = st.pts[donePoint_];
            if (donePoint_ > 0) {
                const Pt& q = st.pts[donePoint_ - 1];
                g.line(q.x, q.y, p.x, p.y, st.width, st.color);
            }
            if (st.width > 2) g.circle(p.x, p.y, r, st.color);
            else g.rect(p.x - r, p.y - r, st.width, st.width, st.color);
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
    g.rect(40, 30, 320, 200, kPaper);
    g.setDepth(depth::kContent);
    g.image(img_, 40, 30);
    const Note* n = notes::find(id_);
    if (n && !n->body.empty()) g.text(n->body.c_str(), 356, 34, 0.45f, kInkSoft, Align::Right);
    else g.text(" Add a title", 356, 34, 0.4f, fade(kInkSoft, 0.7f), Align::Right);
}

void ScribbleScene::drawBottom(Gfx& g)
{
    g.rect(0, 0, kCanvasW, kCanvasH, kPaper);
    for (float y = 24; y < kCanvasH; y += 22) g.rect(8, y, kCanvasW - 16, 1, hex(0xE0B040, 0x28));
    g.image(img_, 0, 0);
    if (strokes_.empty() && !drawing_)
        g.text("Draw anywhere on this page", 160, 90, 0.5f, fade(kInkSoft, 0.6f), Align::Center);

    g.rect(0, kCanvasH, 320, 240 - kCanvasH, ui(hex(0xEEF3F8)));
    for (int i = 0; i < kInkCount; i++) {
        const float cx = kSwX + i * kSwW + kSwW * 0.5f - 1, cy = kBarY + kBarH * 0.5f;
        if (i == color_ && !eraser_) g.circle(cx, cy, 13, fade(kInks[i], 0.3f));
        g.circle(cx, cy, 9, kInks[i]);
    }
    // Pen size preview
    g.roundRect(kSizeX, kBarY, kSizeW, kBarH, 10, ui(hex(0xFFFFFF, 0xE8)));
    g.circle(kSizeX + kSizeW * 0.5f, kBarY + kBarH * 0.5f, kWidths[size_] * 0.5f + 1, eraser_ ? kInkSoft : kInks[color_]);
    drawChip(g, kEraseX, kBarY, kEraseW, kBarH, "Erase", eraser_, false, kAccentDeep);
    drawChip(g, kUndoX, kBarY, kUndoW, kBarH, "Undo", false, held_ == 0, kAccentDeep);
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
