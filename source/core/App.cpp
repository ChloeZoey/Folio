#include "core/App.hpp"

#include <3ds.h>
#include <algorithm>

#include "core/Clock.hpp"
#include "scenes/LauncherScene.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

namespace {
constexpr float kTransitionSeconds = 0.32f;
constexpr float kToastSeconds = 1.8f;
constexpr int kMaxDrawObjects = 8192;

float smoothstep(float t) { return t * t * (3.0f - 2.0f * t); }
}

bool App::init()
{
    gfxInitDefault();
    gfxSet3D(true);
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(kMaxDrawObjects);
    C2D_Prepare();

    topLeft_ = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    topRight_ = C2D_CreateScreenTarget(GFX_TOP, GFX_RIGHT);
    bottom_ = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);

    romfsOk_ = R_SUCCEEDED(romfsInit());
    status_.init();
    gfx_.init();
    hidSetRepeatParameters(18, 5);   // frames before repeat, frames between repeats

    stack_.push_back(std::make_unique<LauncherScene>());
    return true;
}

void App::fini()
{
    tr_.leaving.reset();
    pendingPush_.reset();
    stack_.clear();

    gfx_.fini();
    status_.fini();
    if (romfsOk_) romfsExit();
    C2D_Fini();
    C3D_Fini();
    gfxExit();
}

void App::run()
{
    u64 last = rtc::nowMs();
    while (running_ && aptMainLoop()) {
        u64 now = rtc::nowMs();
        // Clamp so a long sleep doesn't cause one giant animation step.
        float dt = std::clamp((float)(now - last) / 1000.0f, 0.0f, 0.1f);
        last = now;

        input_.scan();
        status_.poll(now);
        update(dt);
        render();
    }
}

void App::push(std::unique_ptr<Scene> scene)
{
    if (tr_.active || pendingPush_ || pendingPop_) return;
    pendingPush_ = std::move(scene);
}

void App::pop()
{
    if (tr_.active || pendingPush_ || pendingPop_ || stack_.size() <= 1) return;
    pendingPop_ = true;
}

void App::toast(const char* message)
{
    toast_ = message;
    toastTime_ = kToastSeconds;
}

void App::update(float dt)
{
    time_ += dt;
    if (toastTime_ > 0) toastTime_ -= dt;

    if (tr_.active) {
        // Input is ignored mid-transition so taps can't land on a fading scene.
        tr_.t += dt / kTransitionSeconds;
        if (tr_.t >= 1.0f) {
            tr_.active = false;
            tr_.leaving.reset();
            tr_.from = nullptr;
        }
        return;
    }

    if (!stack_.empty()) stack_.back()->update(*this, input_, dt);
    applyPending();
}

void App::applyPending()
{
    if (pendingPush_) {
        tr_.from = stack_.empty() ? nullptr : stack_.back().get();
        tr_.isPop = false;
        stack_.push_back(std::move(pendingPush_));
        tr_.active = tr_.from != nullptr;
        tr_.t = 0.0f;
    } else if (pendingPop_) {
        pendingPop_ = false;
        tr_.leaving = std::move(stack_.back());
        stack_.pop_back();
        tr_.from = tr_.leaving.get();
        tr_.isPop = true;
        tr_.active = true;
        tr_.t = 0.0f;
    }
}

void App::render()
{
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    gfx_.beginFrame();

    const float slider = osGet3DSliderState();
    gfx_.beginScreen(topLeft_, true, slider, theme::kBgTop1);
    drawScreen(true);
    if (slider > 0.0f) {
        gfx_.beginScreen(topRight_, true, -slider, theme::kBgTop1);
        drawScreen(true);
    }

    gfx_.beginScreen(bottom_, false, 0.0f, theme::kBgBottom1);
    drawScreen(false);

    C3D_FrameEnd(0);
}

void App::drawScene(Scene& scene, bool top)
{
    if (top) scene.drawTop(gfx_);
    else scene.drawBottom(gfx_);
    gfx_.setDepth(0.0f);
}

void App::drawScreen(bool top)
{
    gfx_.setDepth(theme::depth::kBackground);
    drawBackdrop(gfx_, time_);
    gfx_.setDepth(0.0f);

    if (tr_.active) {
        // First half: the old scene zooms and fades out. Second half: the new
        // one zooms into place. Pushing zooms "inward", popping "outward".
        const bool firstHalf = tr_.t < 0.5f;
        const float local = smoothstep(firstHalf ? tr_.t * 2.0f : (tr_.t - 0.5f) * 2.0f);
        Scene* scene = firstHalf ? tr_.from : stack_.back().get();
        const float zoom = 0.06f;
        float scale, veil;
        if (firstHalf) {
            scale = tr_.isPop ? 1.0f - zoom * local : 1.0f + zoom * local;
            veil = local;
        } else {
            scale = tr_.isPop ? 1.0f + zoom * (1.0f - local) : 1.0f - zoom * (1.0f - local);
            veil = 1.0f - local;
        }

        const float cx = gfx_.width() * 0.5f, cy = gfx_.height() * 0.5f;
        C2D_ViewTranslate(cx, cy);
        C2D_ViewScale(scale, scale);
        C2D_ViewTranslate(-cx, -cy);
        drawScene(*scene, top);
        C2D_ViewReset();

        gfx_.setDepth(theme::depth::kBackground);
        drawBackdrop(gfx_, time_, veil);
        gfx_.setDepth(0.0f);
    } else if (!stack_.empty()) {
        drawScene(*stack_.back(), top);
    }

    if (top) {
        Scene* titled = (tr_.active && tr_.t < 0.5f) ? tr_.from : stack_.back().get();
        drawStatusBar(gfx_, titled->title(), status_);
    } else if (toastTime_ > 0) {
        const float a = std::min(1.0f, toastTime_ / 0.3f);
        const float scale = 0.5f;
        const float w = gfx_.textWidth(toast_.c_str(), scale) + 28;
        const float h = 26, x = (Gfx::kBottomW - w) * 0.5f, y = 168;
        gfx_.roundRect(x, y + 2, w, h, 13, theme::fade(theme::kShadow, a));
        gfx_.roundRect(x, y, w, h, 13, theme::fade(theme::hex(0x24303C, 0xE6), a));
        gfx_.text(toast_.c_str(), Gfx::kBottomW * 0.5f, y + (h - gfx_.lineHeight(scale)) * 0.5f,
                  scale, theme::fade(theme::kWhite, a), Align::Center);
    }
}
