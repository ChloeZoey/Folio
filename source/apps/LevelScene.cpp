#include "apps/LevelScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

#include "core/App.hpp"
#include "core/DebugOpen.hpp"
#include "core/Input.hpp"
#include "core/Json.hpp"
#include "core/Sound.hpp"
#include "core/Storage.hpp"
#include "scenes/DialogScene.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

using namespace theme;
using level::Vec3;

namespace {
const char* kFile = "level.json";
constexpr float kPi = 3.14159265f;

const u32 kAccentLevel = hex(0x6FA819);
const u32 kHoldColor = hex(0xF0761C);

constexpr float kLevelIn = 0.5f;    // "level" within this many degrees...
constexpr float kLevelOut = 0.7f;   // ...until it drifts past this (no flicker)
constexpr float kCalSeconds = 1.2f;
constexpr float kMaxCal = 10.0f;    // refuse calibrations further off than this

constexpr float kSegX = 44, kSegY = 6, kSegW = 270, kSegH = 26;
constexpr float kPanelX = 8, kPanelY = 40, kPanelW = 304, kPanelH = 136;
constexpr float kBtnY = 184, kBtnW = 96, kBtnH = 48;
constexpr float kBtnX[3] = {8, 112, 216};

// Stereo layers for the instruments: the housing sinks behind the screen,
// the markings sit just above the liquid and the bubble floats at the front.
constexpr float kDepthHousing = depth::kBackground + 2;   // -6
constexpr float kDepthMarks = depth::kPanel;              // -3
constexpr float kDepthBubble = depth::kHero;              //  0

const char* const kModeNames[] = {"Surface", "Edge", "Angle"};

u32 liquid() { return g_dark ? hex(0x7FA82A) : hex(0xC9E86B); }
u32 liquidLight() { return g_dark ? hex(0x9CC43E) : hex(0xE4F7A6); }
u32 housing() { return g_dark ? hex(0x3A4652) : hex(0xE3E9EE); }

// "1.2°", never "-0.0°".
void fmtDeg(char* out, size_t n, float v)
{
    if (std::fabs(v) < 0.05f) v = 0;
    snprintf(out, n, "%.1f°", v);
}

void pill(Gfx& g, float cx, float y, const char* label, u32 color)
{
    const float s = 0.45f, w = g.textWidth(label, s) + 18, h = 20;
    g.roundRect(cx - w * 0.5f, y, w, h, h * 0.5f, color);
    g.text(label, cx, y + (h - g.lineHeight(s)) * 0.5f, s, kWhite, Align::Center);
}
} // namespace

LevelScene::LevelScene()
{
    // The accelerometer is off until someone asks for it; turned off again
    // in the destructor so it doesn't run (and draw power) elsewhere.
    HIDUSER_EnableAccelerometer();
    load();
}

LevelScene::~LevelScene()
{
    HIDUSER_DisableAccelerometer();
    save();
}

void LevelScene::load()
{
    json::Ref root = json::load(storage::path(kFile));
    if (!root) return;
    calX_ = (float)json::real(root.get(), "surfaceX", 0);
    calY_ = (float)json::real(root.get(), "surfaceY", 0);
    calEdge_ = (float)json::real(root.get(), "edge", 0);
    mode_ = std::clamp((int)json::integer(root.get(), "mode", Surface), 0, kModes - 1);
}

void LevelScene::save() const
{
    json::Ref root(json_object());
    json::set(root.get(), "surfaceX", (double)calX_);
    json::set(root.get(), "surfaceY", (double)calY_);
    json::set(root.get(), "edge", (double)calEdge_);
    json::set(root.get(), "mode", mode_);
    json::save(storage::path(kFile), root.get());
}

// --- readings ---------------------------------------------------------------

level::Tilt2 LevelScene::surface() const
{
    level::Tilt2 t = level::surfaceTilt(view());
    t.x -= calX_;
    t.y -= calY_;
    return t;
}

level::EdgeTilt LevelScene::edge() const { return level::edgeTilt(view(), calEdge_); }

float LevelScene::angle() const
{
    return hasZero_ ? level::angleBetween(zero_, view()) : level::incline(view());
}

float LevelScene::error() const
{
    switch (mode_) {
    case Surface: { const level::Tilt2 t = surface(); return std::hypot(t.x, t.y); }
    case Edge: return std::fabs(edge().tilt);
    default: {   // 0, 90 or 180: level/parallel, plumb/square
        const float a = angle();
        return std::min({a, std::fabs(a - 90.0f), 180.0f - a});
    }
    }
}

bool LevelScene::flatEnough() const
{
    const float inc = level::incline(view());
    if (mode_ == Surface) return inc < 35.0f;
    if (mode_ == Edge) return inc > 55.0f && inc < 125.0f;
    return true;
}

// --- actions ------------------------------------------------------------------

void LevelScene::flash(const char* msg, bool error)
{
    msg_ = msg;
    msgError_ = error;
    msgTime_ = 2.5f;
}

void LevelScene::setMode(int m)
{
    m = std::clamp(m, 0, kModes - 1);
    if (m == mode_) return;
    mode_ = m;
    hold_ = false;
    level_ = false;
    msg_ = nullptr;
    sound::play(Sfx::Toggle);
}

void LevelScene::startCalibration()
{
    if (!ready_) { flash("No reading from the motion sensor", true); sound::play(Sfx::Error); return; }
    if (!flatEnough()) {
        flash(mode_ == Surface ? "Lay it flat to calibrate" : "Stand it on its edge to calibrate", true);
        sound::play(Sfx::Error);
        return;
    }
    hold_ = false;
    calibrating_ = true;
    calTime_ = 0;
    calSum_ = Vec3{0, 0, 0};
    calCount_ = 0;
    sound::play(Sfx::Tap);
}

void LevelScene::finishCalibration()
{
    calibrating_ = false;
    if (calCount_ == 0) return;
    const Vec3 avg = level::normalized(calSum_);
    if (mode_ == Surface) {
        const level::Tilt2 t = level::surfaceTilt(avg);
        if (std::fabs(t.x) > kMaxCal || std::fabs(t.y) > kMaxCal) {
            flash("Too far from level to calibrate", true);
            sound::play(Sfx::Error);
            return;
        }
        calX_ = t.x;
        calY_ = t.y;
    } else {
        const level::EdgeTilt e = level::edgeTilt(avg);   // uncalibrated
        if (std::fabs(e.tilt) > kMaxCal) {
            flash("Too far from level to calibrate", true);
            sound::play(Sfx::Error);
            return;
        }
        calEdge_ = e.tilt;
    }
    up_ = avg;
    save();
    flash("Calibrated: this now reads 0.0°");
    sound::play(Sfx::Success);
}

void LevelScene::primary()
{
    if (mode_ == Angle) {
        if (!ready_) { sound::play(Sfx::Error); return; }
        zero_ = level::normalized(view());
        hasZero_ = true;
        hold_ = false;
        flash("Zero set: now move it to the other surface");
        sound::play(Sfx::Success);
    } else {
        startCalibration();
    }
}

void LevelScene::secondary(App& app)
{
    if (mode_ == Angle) {
        if (!hasZero_) { flash("No zero set: measuring from horizontal"); sound::play(Sfx::Error); return; }
        hasZero_ = false;
        flash("Zero cleared: measuring from horizontal");
        sound::play(Sfx::Close);
        return;
    }
    if (calX_ == 0 && calY_ == 0 && calEdge_ == 0) {
        flash("Not calibrated yet");
        sound::play(Sfx::Error);
        return;
    }
    sound::play(Sfx::Open);
    app.push(std::make_unique<DialogScene>(
        "Reset calibration?", "Surface and Edge readings go back to the sensor's own zero.",
        "Reset", "Cancel", [this](App&, bool ok) {
            if (!ok) return;
            calX_ = calY_ = calEdge_ = 0;
            save();
            flash("Calibration reset");
        }, true));
}

void LevelScene::toggleHold()
{
    if (!ready_ || calibrating_) return;
    hold_ = !hold_;
    if (hold_) held_ = up_;
    sound::play(Sfx::Toggle);
}

// --- update -------------------------------------------------------------------

void LevelScene::update(App& app, const Input& in, float dt)
{
    const bool backTap = back_.update(in);

    // Sensor.
    accelVector a{};
    hidAccelRead(&a);
    if (debugDemo()) {   // screenshots: a gently wobbling console
        demoT_ += dt;
        const float wx = 0.035f * std::sin(demoT_ * 0.7f), wz = 0.02f * std::cos(demoT_ * 0.5f);
        const Vec3 up = mode_ == Edge ? Vec3{wx, 0.05f, 1} : Vec3{wx, 1, mode_ == Angle ? 0.6f : wz};
        a.x = (s16)(level::kSignX * up.x * level::kRawPerG);
        a.y = (s16)(level::kSignY * up.y * level::kRawPerG);
        a.z = (s16)(level::kSignZ * up.z * level::kRawPerG);
    }
    if (a.x || a.y || a.z) {
        const Vec3 raw = level::upFromRaw(a.x, a.y, a.z);
        rawG_ = level::length(raw);
        const Vec3 target = level::normalized(raw);
        up_ = ready_ ? level::normalized(level::smooth(up_, target, dt)) : target;
        ready_ = true;
        sinceReading_ = 0;
        if (calibrating_) {
            calSum_.x += target.x; calSum_.y += target.y; calSum_.z += target.z;
            calCount_++;
        }
    } else {
        sinceReading_ += dt;
        if (sinceReading_ > 1.0f) ready_ = false;
    }

    if (msgTime_ > 0 && (msgTime_ -= dt) <= 0) msg_ = nullptr;
    if (tickCooldown_ > 0) tickCooldown_ -= dt;

    // Back always works; while calibrating it cancels the calibration first.
    if (in.pressed(KEY_B) || backTap) {
        if (calibrating_) {
            calibrating_ = false;
            flash("Calibration cancelled");
            sound::play(Sfx::Close);
            return;
        }
        sound::play(Sfx::Close);
        app.pop();
        return;
    }

    if (calibrating_) {
        calTime_ += dt;
        if (calTime_ >= kCalSeconds) finishCalibration();
        pressed_ = -1;
        return;
    }

    // Modes: tap a segment, or L / R.
    int hit = segmentedHit(in, kSegX, kSegY, kSegW, kSegH, kModes);
    if (in.pressed(KEY_L)) hit = mode_ - 1;
    if (in.pressed(KEY_R)) hit = mode_ + 1;
    if (hit >= 0 && hit < kModes) setMode(hit);

    pressed_ = -1;
    for (int i = 0; i < 3; i++)
        if (in.holdingIn(kBtnX[i], kBtnY, kBtnW, kBtnH)) pressed_ = i;

    if (in.pressed(KEY_X) || (mode_ == Angle && in.pressed(KEY_A)) || in.tappedIn(kBtnX[0], kBtnY, kBtnW, kBtnH))
        primary();
    else if (in.pressed(KEY_SELECT) || in.tappedIn(kBtnX[1], kBtnY, kBtnW, kBtnH))
        secondary(app);
    else if (in.pressed(KEY_Y) || in.tappedIn(kBtnX[2], kBtnY, kBtnW, kBtnH))
        toggleHold();

    // The "level" highlight, with a soft tick on arriving there.
    const bool ok = ready_ && flatEnough();
    const float err = error();
    if (!level_ && ok && err <= kLevelIn) {
        level_ = true;
        if (!hold_ && tickCooldown_ <= 0) {
            sound::play(Sfx::Tap);
            tickCooldown_ = 0.4f;
        }
    } else if (level_ && (!ok || err > kLevelOut)) {
        level_ = false;
    }
}

// --- top screen -----------------------------------------------------------------

void LevelScene::drawVial(Gfx& g)
{
    const float cx = 200, cy = 130, rim = 104, rl = 98, rb = 18;
    const float travel = rl - rb - 3;
    const level::Tilt2 t = surface();
    const bool on = level_ && flatEnough();

    g.setDepth(kDepthHousing);
    g.circle(cx, cy + 4, rim, kShadow);
    g.circle(cx, cy, rim, housing());
    g.ring(cx, cy, rl, rim, inkA(0x24), 64);
    g.circle(cx, cy, rl, liquid());
    g.circle(cx - 14, cy - 16, rl - 30, fade(liquidLight(), 0.55f));

    // Rings where the bubble's edge sits at 0.5 (the target), 2 and 10 degrees.
    g.setDepth(kDepthMarks);
    g.line(cx - rl, cy, cx + rl, cy, 1, inkA(0x30));
    g.line(cx, cy - rl, cx, cy + rl, 1, inkA(0x30));
    const float marks[3] = {0.5f, 2.0f, 10.0f};
    for (int i = 0; i < 3; i++) {
        const float r = rb + level::bubbleFraction(marks[i]) * travel;
        g.ring(cx, cy, r, r + (i == 0 ? 2.5f : 1.2f), i == 0 && on ? kGood : inkA(i == 0 ? 0x80 : 0x40), 48);
        if (i > 0) g.text(i == 1 ? "2°" : "10°", cx + r * 0.71f + 2, cy - r * 0.71f - 14, 0.36f, inkA(0x90));
    }

    // Bubble: floats to the higher side.
    float bx = cx, by = cy;
    const float total = std::hypot(t.x, t.y);
    if (total > 1e-3f && flatEnough()) {
        const float d = level::bubbleFraction(total) * travel;
        bx += t.x / total * d;
        by -= t.y / total * d;   // far side (hinge) up = towards the top of the screen
    } else if (!flatEnough() && ready_) {
        // Way off: pin it against the rim on the high side.
        const float h = std::hypot(view().x, view().z);
        if (h > 1e-3f) { bx += view().x / h * travel; by -= view().z / h * travel; }
    }
    g.setDepth(kDepthBubble);
    g.circle(bx, by + 2, rb, fade(kShadow, 0.8f));
    g.circle(bx, by, rb, on ? hex(0xEFFFF2, 0xF0) : hex(0xFFFFFF, 0xE0));
    g.ring(bx, by, rb - 2, rb, on ? kGood : inkA(0x30), 32);
    g.circle(bx - 6, by - 6, 5, hex(0xFFFFFF, 0xF0));

    // Side readouts.
    g.setDepth(depth::kContent);
    char buf[24];
    const float lx = 50, rx = 350;
    g.text("Left – right", lx, 60, 0.42f, kInkSoft, Align::Center);
    fmtDeg(buf, sizeof buf, std::fabs(t.x));
    g.text(buf, lx, 78, 0.8f, on ? kGood : kInk, Align::Center);
    g.text(std::fabs(t.x) < 0.05f ? "" : t.x > 0 ? "right high" : "left high", lx, 112, 0.4f, kInkSoft, Align::Center);
    g.text("Front – back", rx, 60, 0.42f, kInkSoft, Align::Center);
    fmtDeg(buf, sizeof buf, std::fabs(t.y));
    g.text(buf, rx, 78, 0.8f, on ? kGood : kInk, Align::Center);
    g.text(std::fabs(t.y) < 0.05f ? "" : t.y > 0 ? "back high" : "front high", rx, 112, 0.4f, kInkSoft, Align::Center);
}

void LevelScene::drawTube(Gfx& g)
{
    const level::EdgeTilt e = edge();
    const bool horiz = e.alongX != 0;
    const bool on = level_ && flatEnough();
    // Tube centre and size along/across its axis.
    const float cx = horiz ? 200 : 120, cy = horiz ? 100 : 130;
    const float len = horiz ? 340 : 190, thick = 60, bubbleLen = 66, bubbleThick = 38;
    const float travel = len * 0.5f - bubbleLen * 0.5f - 6;
    // A box centred at (ax along, 0 across) from the tube centre.
    auto box = [&](float along, float l, float w, float r, u32 c, float dy = 0) {
        if (horiz) g.roundRect(cx + along - l * 0.5f, cy - w * 0.5f + dy, l, w, r, c);
        else g.roundRect(cx - w * 0.5f, cy + along - l * 0.5f + dy, w, l, r, c);
    };
    auto mark = [&](float along, float w, u32 c) {
        if (horiz) g.line(cx + along, cy - thick * 0.5f + 4, cx + along, cy + thick * 0.5f - 4, w, c);
        else g.line(cx - thick * 0.5f + 4, cy + along, cx + thick * 0.5f - 4, cy + along, w, c);
    };

    g.setDepth(kDepthHousing);
    box(0, len + 16, thick + 16, 16, kShadow, 4);
    box(0, len + 16, thick + 16, 16, housing());
    box(0, len, thick, thick * 0.5f, liquid());
    if (horiz) g.roundRect(cx - len * 0.5f + 14, cy - thick * 0.5f + 5, len - 28, thick * 0.3f, 8, fade(liquidLight(), 0.7f));
    else g.roundRect(cx - thick * 0.5f + 5, cy - len * 0.5f + 14, thick * 0.3f, len - 28, 8, fade(liquidLight(), 0.7f));

    g.setDepth(kDepthMarks);
    const float marks[3] = {0.5f, 2.0f, 10.0f};
    for (int i = 0; i < 3; i++) {
        const float off = bubbleLen * 0.5f + level::bubbleFraction(marks[i]) * travel;
        const u32 c = i == 0 ? (on ? kGood : inkA(0x90)) : inkA(0x40);
        mark(-off, i == 0 ? 2.5f : 1.2f, c);
        mark(off, i == 0 ? 2.5f : 1.2f, c);
    }

    // Bubble: moves towards the higher end. Screen offset along the tube is
    // sign(tilt) * travel fraction, in the direction (alongX, alongY).
    float s = 0;
    if (flatEnough()) s = (e.tilt < 0 ? -1.0f : 1.0f) * level::bubbleFraction(e.tilt) * travel;
    const float along = horiz ? s * e.alongX : s * e.alongY;
    g.setDepth(kDepthBubble);
    box(along, bubbleLen, bubbleThick, bubbleThick * 0.5f, fade(kShadow, 0.8f), 2);
    box(along, bubbleLen, bubbleThick, bubbleThick * 0.5f, on ? hex(0xEFFFF2, 0xF0) : hex(0xFFFFFF, 0xE0));
    if (horiz) g.roundRect(cx + along - bubbleLen * 0.5f + 8, cy - bubbleThick * 0.5f + 5, bubbleLen - 30, 7, 3.5f, hex(0xFFFFFF, 0xF0));
    else g.roundRect(cx - bubbleThick * 0.5f + 5, cy + along - bubbleLen * 0.5f + 8, 7, bubbleLen - 30, 3.5f, hex(0xFFFFFF, 0xF0));

    // Readout below (or beside) the tube.
    g.setDepth(depth::kContent);
    char buf[24];
    fmtDeg(buf, sizeof buf, std::fabs(e.tilt));
    const float tx = horiz ? 200 : 290, ty = horiz ? 152 : 92;
    g.text(buf, tx, ty, 1.3f, on ? kGood : kInk, Align::Center);
    const char* hint = !flatEnough() ? "Stand it on an edge" : on ? "Level" : nullptr;
    if (!hint) {
        // Which end is high, in the console's own terms.
        const float hx = (e.tilt > 0 ? 1 : -1) * e.alongX, hy = (e.tilt > 0 ? 1 : -1) * e.alongY;
        hint = hx > 0 ? "Right end high" : hx < 0 ? "Left end high" : hy > 0 ? "Front end high" : "Hinge end high";
    }
    g.text(hint, tx, ty + 46, 0.5f, on ? kGood : kInkSoft, Align::Center);
}

void LevelScene::drawProtractor(Gfx& g)
{
    const float cx = 200, cy = 226, r = 168;
    const float a = angle();
    const bool on = level_;

    g.setDepth(kDepthHousing);
    g.pie(cx, cy + 3, r + 8, kPi, 2 * kPi, kShadow, 48);
    g.pie(cx, cy, r + 8, kPi, 2 * kPi, housing(), 48);
    g.pie(cx, cy, r, kPi, 2 * kPi, fade(liquidLight(), 0.8f), 48);

    g.setDepth(kDepthMarks);
    for (int d = 0; d <= 180; d += 5) {
        const float t = d * kPi / 180, c = std::cos(t), s = std::sin(t);
        const float in = r - (d % 30 == 0 ? 18 : d % 10 == 0 ? 11 : 6);
        g.line(cx + c * in, cy - s * in, cx + c * r, cy - s * r, d % 10 == 0 ? 1.6f : 1.0f, inkA(0x70));
        if (d % 30 == 0) {
            char lb[8];
            snprintf(lb, sizeof lb, "%d", d);
            g.text(lb, cx + c * (r - 32), cy - s * (r - 32) - 8, 0.38f, kInkSoft, Align::Center);
        }
    }
    // The swept angle, from the right-hand baseline anticlockwise.
    if (a > 0.05f) g.pie(cx, cy, r - 40, 2 * kPi - a * kPi / 180, 2 * kPi, fade(on ? kGood : kAccentLevel, 0.35f), 32);

    g.setDepth(kDepthBubble);
    const float t = a * kPi / 180;
    g.line(cx, cy, cx + std::cos(t) * (r - 4), cy - std::sin(t) * (r - 4), 3, on ? kGood : kAccentLevel);
    g.circle(cx, cy, 7, on ? kGood : kAccentLevel);

    g.setDepth(depth::kContent);
    char buf[24];
    fmtDeg(buf, sizeof buf, a);
    drawPanel(g, 140, 120, 120, 62, 12);
    g.text(buf, cx, 124, 1.1f, on ? kGood : kInk, Align::Center);
    g.text(hasZero_ ? "from zero" : "from horizontal", cx, 160, 0.42f, kInkSoft, Align::Center);
}

void LevelScene::drawTop(Gfx& g)
{
    if (mode_ == Surface) drawVial(g);
    else if (mode_ == Edge) drawTube(g);
    else drawProtractor(g);

    // Badges in the bottom corners (top corners around the protractor).
    g.setDepth(depth::kHero);
    const float badgeY = mode_ == Angle ? 28 : 206;
    if (level_) {
        const char* word = "LEVEL";
        if (mode_ == Angle) {
            const float a = angle();
            const bool right = std::fabs(a - 90) <= kLevelOut;
            word = hasZero_ ? (right ? "SQUARE" : "PARALLEL") : (right ? "PLUMB" : "LEVEL");
        }
        pill(g, 50, badgeY, word, kGood);
    }
    if (hold_) pill(g, 350, badgeY, "HOLD", kHoldColor);
}

// --- bottom screen --------------------------------------------------------------

void LevelScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    drawSegmented(g, kSegX, kSegY, kSegW, kSegH, kModeNames, kModes, mode_, kAccentLevel);
    drawPanel(g, kPanelX, kPanelY, kPanelW, kPanelH);

    const bool on = level_;
    const u32 valueColor = on ? kGood : kInk;
    char buf[48];
    if (mode_ == Surface) {
        const level::Tilt2 t = surface();
        const float cols[2] = {84, 236};
        const float vals[2] = {t.x, t.y};
        const char* labels[2] = {"Left – right", "Front – back"};
        const char* hi[2][2] = {{"Left side high", "Right side high"}, {"Front high", "Back (hinge) high"}};
        g.line(160, 50, 160, 126, 1, inkA(0x20));
        for (int i = 0; i < 2; i++) {
            g.text(labels[i], cols[i], 48, 0.45f, kInkSoft, Align::Center);
            fmtDeg(buf, sizeof buf, std::fabs(vals[i]));
            g.text(buf, cols[i], 66, 1.05f, valueColor, Align::Center);
            if (std::fabs(vals[i]) >= 0.05f)
                g.text(hi[i][vals[i] > 0], cols[i], 104, 0.42f, kInkSoft, Align::Center);
        }
    } else if (mode_ == Edge) {
        const level::EdgeTilt e = edge();
        g.text("Tilt along the edge", 160, 48, 0.45f, kInkSoft, Align::Center);
        fmtDeg(buf, sizeof buf, std::fabs(e.tilt));
        g.text(buf, 160, 64, 1.3f, valueColor, Align::Center);
        static const char* kEdges[4] = {"On the hinge edge", "On its right side", "Standing on its front edge", "On its left side"};
        g.text(kEdges[e.quadrant == 2 ? 0 : e.quadrant + 2], 160, 108, 0.42f, kInkSoft, Align::Center);
    } else {
        const float a = angle();
        g.text(hasZero_ ? "Angle from zero" : "Angle from horizontal", 160, 48, 0.45f, kInkSoft, Align::Center);
        fmtDeg(buf, sizeof buf, a);
        g.text(buf, 160, 64, 1.3f, valueColor, Align::Center);
        char other[16];
        fmtDeg(other, sizeof other, 180.0f - a);
        snprintf(buf, sizeof buf, "Other side %s", other);
        g.text(buf, 160, 108, 0.42f, kInkSoft, Align::Center);
    }

    // Status line: messages first, then the state of the reading.
    const char* status = nullptr;
    u32 statusColor = kInkSoft;
    if (calibrating_) status = "Calibrating: keep it still…";
    else if (msg_) { status = msg_; statusColor = msgError_ ? kDanger : kInk; }
    else if (!ready_) status = "Waiting for the motion sensor…";
    else if (hold_) { status = "Reading held ( to release)"; statusColor = kHoldColor; }
    else if (!flatEnough()) status = mode_ == Surface ? "Lay the console flat, screens up" : "Stand the console on an edge";
    else if (std::fabs(rawG_ - 1.0f) > 0.08f) status = "Hold it still…";
    else if (on) { status = mode_ == Angle ? "Right on a mark" : "Level"; statusColor = kGood; }
    else if (mode_ == Angle && !hasZero_) status = " Set zero to measure between two surfaces";
    if (status) g.text(status, 160, 130, 0.48f, statusColor, Align::Center);
    if (calibrating_) {
        const float w = 200, f = std::min(1.0f, calTime_ / kCalSeconds);
        g.roundRect(60, 154, w, 6, 3, inkA(0x20));
        g.roundRect(60, 154, w * f, 6, 3, kAccentLevel);
    } else {
        const bool cal = mode_ == Surface ? (calX_ != 0 || calY_ != 0) : calEdge_ != 0;
        const char* sub = mode_ == Angle ? (hasZero_ ? "Zero set" : "No zero set") : cal ? "Calibrated" : "Not calibrated";
        g.text(sub, 160, 152, 0.4f, kInkSoft, Align::Center);
    }

    // Buttons.
    const bool angleMode = mode_ == Angle;
    const bool canReset = angleMode ? hasZero_ : (calX_ != 0 || calY_ != 0 || calEdge_ != 0);
    drawButton(g, kBtnX[0], kBtnY, kBtnW, kBtnH, angleMode ? " Zero" : " Calibrate", pressed_ == 0, kAccentLevel);
    // The middle button is on SELECT, which has no symbol: its prompt is the
    // word, in small type above the label. With nothing to reset it is a
    // slate mixed toward the backdrop, so it reads as muted in light and dark.
    const u32 slate = hex(0x5E6E86);
    drawButton(g, kBtnX[1], kBtnY, kBtnW, kBtnH, "", pressed_ == 1,
               canReset ? slate : lerp(slate, kBgBottom0, 0.5f));
    {
        const float top = kBtnY + (pressed_ == 1 ? 2.0f : 0.0f);   // drawButton's press offset
        const float ps = 0.36f, ls = 0.6f;
        const float y0 = top + (kBtnH - g.lineHeight(ps) - g.lineHeight(ls)) * 0.5f;
        const float cx = kBtnX[1] + kBtnW * 0.5f;
        g.text("SELECT", cx, y0, ps, fade(kWhite, 0.85f), Align::Center);
        g.text(angleMode ? "Clear" : "Reset", cx, y0 + g.lineHeight(ps), ls, kWhite, Align::Center);
    }
    drawButton(g, kBtnX[2], kBtnY, kBtnW, kBtnH, hold_ ? " Release" : " Hold", pressed_ == 2,
               hold_ ? kHoldColor : slate);
}
