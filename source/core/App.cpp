#include "core/App.hpp"

#include <3ds.h>
#include <algorithm>

#include "apps/Services.hpp"
#include "core/Backlight.hpp"
#include "core/Clock.hpp"
#include "core/Crypto.hpp"
#include "core/DebugOpen.hpp"
#include "core/Lock.hpp"
#include "core/Settings.hpp"
#include "core/Sound.hpp"
#include "core/Storage.hpp"
#include "hw/HandwritingStore.hpp"
#include "ui/Focus.hpp"
#include "scenes/LauncherScene.hpp"
#include "scenes/LockScene.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

namespace {
constexpr float kSceneSeconds = 0.32f;
constexpr float kOverlaySeconds = 0.24f;
constexpr float kToastSeconds = 1.8f;
constexpr int kMaxDrawObjects = 8192;
constexpr float kOverlayDim = 0.45f;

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

    osSetSpeedupEnable(true);   // New 3DS: 804 MHz + L2 cache (handwriting recognition benefits)
    romfsOk_ = R_SUCCEEDED(romfsInit());
    storage::init();
    settings().load();
    hwstore::preload();   // dictionary for word suggestions/handwriting, in the background
    crypto::init();
    sound::init();
    backlight::init();
    services::init();
    status_.init();
    gfx_.init();
    hidSetRepeatParameters(18, 5);   // frames before repeat, frames between repeats

    stack_.push_back(std::make_unique<LauncherScene>());
    debugAutoOpen(*this);
    // Locked from the start: placed directly on the stack, so nothing behind
    // it is ever shown (and encrypted data isn't loaded until it's unlocked).
    if (lock::enabled()) stack_.push_back(std::make_unique<LockScene>(LockScene::Unlock, lock::type()));
    aptHook(&aptHook_, aptCallback, this);
    return true;
}

void App::fini()
{
    aptUnhook(&aptHook_);
    tr_.leaving.reset();
    ops_.clear();
    stack_.clear();   // scenes may save as they close
    storage::shutdown();
    hwstore::finishPreload();

    gfx_.fini();
    status_.fini();
    sound::fini();
    backlight::fini();
    crypto::fini();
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
    if (scene) ops_.push_back(Op{std::move(scene)});
}

void App::pop()
{
    ops_.push_back(Op{nullptr});
}

void App::goHome()
{
    sound::play(Sfx::Close);
    // Drop everything between the launcher and the top instantly, then
    // animate the final step back to the launcher.
    while (stack_.size() > 2) stack_.erase(stack_.end() - 2);
    pop();
}

void App::toast(const char* message)
{
    toast_ = message;
    toastTime_ = kToastSeconds;
}

void App::aptCallback(APT_HookType hook, void* param)
{
    App* app = (App*)param;
    if (hook == APTHOOK_ONSUSPEND || hook == APTHOOK_ONSLEEP || hook == APTHOOK_ONEXIT) {
        // The console may be switched off from here: get saves onto the card.
        storage::flush();
        if (!app->awayStartMs_) app->awayStartMs_ = rtc::nowMs();
    } else if (hook == APTHOOK_ONRESTORE || hook == APTHOOK_ONWAKEUP) {
        app->backFromAway_ = true;
    }
}

void App::lockNow()
{
    if (!lock::enabled() || lock::showing()) return;
    lock::setShowing(true);   // set now, so a second request this frame is ignored
    push(std::make_unique<LockScene>(LockScene::Unlock, lock::type()));
}

void App::update(float dt)
{
    time_ += dt;
    {
        int want = settings().theme;
        if (want == 2) {
            const int h = rtc::now().hour;
            want = (h >= 20 || h < 7) ? 1 : 0;
        }
        if ((want == 1) != theme::g_dark) theme::applyTheme(want);
    }
    if (backFromAway_) {
        backFromAway_ = false;
        const u64 away = awayStartMs_ ? rtc::nowMs() - awayStartMs_ : 0;
        awayStartMs_ = 0;
        if (away >= (u64)settings().lockAfterMinutes * 60000ULL) lockNow();
    }
    if (toastTime_ > 0) toastTime_ -= dt;
    services::tick(*this);

    if (tr_.active) {
        // Input is ignored mid-transition so taps can't land on a moving scene.
        tr_.t += dt / (tr_.overlay ? kOverlaySeconds : kSceneSeconds);
        if (tr_.t < 1.0f) return;
        bool wasPop = tr_.isPop;
        tr_ = Transition{};
        if (wasPop && !stack_.empty() && ops_.empty()) stack_.back()->onResume(*this);
    }

    if (!ops_.empty()) {
        startNextOp();
        return;
    }
    Scene* top = stack_.back().get();
    if (stack_.size() > 1 && input_.pressed(KEY_START) && !top->handlesStart()) {
        goHome();
        return;
    }
    if (top != focusScene_) { focus::reset(); focusScene_ = top; }
    const Input in = focus::filter(input_, top->usesFocus());
    top->update(*this, in, dt);
    if (!ops_.empty()) startNextOp();
}

void App::startNextOp()
{
    Op op = std::move(ops_.front());
    ops_.pop_front();

    tr_ = Transition{};
    if (op.scene) {
        tr_.from = stack_.empty() ? nullptr : stack_.back().get();
        tr_.overlay = op.scene->isOverlay();
        stack_.push_back(std::move(op.scene));
        tr_.active = tr_.from != nullptr;
    } else {
        if (stack_.size() <= 1) return;   // never pop the launcher
        tr_.leaving = std::move(stack_.back());
        stack_.pop_back();
        tr_.from = tr_.leaving.get();
        tr_.overlay = tr_.from->isOverlay();
        tr_.isPop = true;
        tr_.active = true;
    }
}

void App::render()
{
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    gfx_.beginFrame();
    for (auto& s : stack_) s->drawOffscreen(gfx_);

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
    if (top) {
        scene.drawTop(gfx_);
    } else {
        // The top scene's controls are recorded for D-pad focus.
        const bool active = !tr_.active && !stack_.empty() && &scene == stack_.back().get();
        if (active) focus::beginRecording();
        scene.drawBottom(gfx_);
        if (active) {
            focus::endRecording();
            gfx_.setDepth(0.0f);
            gfx_.unclip();
            if (scene.usesFocus()) focus::draw(gfx_);
        }
    }
    gfx_.setDepth(0.0f);
    gfx_.unclip();
}

void App::drawDim(float amount)
{
    if (amount <= 0) return;
    gfx_.rect(0, 0, gfx_.width(), gfx_.height(), theme::fade(theme::hex(0x0E1A26, 0xFF), amount));
}

void App::drawLayer(size_t index, bool top)
{
    Scene& s = *stack_[index];
    if (s.isOverlay() && index > 0) {
        drawLayer(index - 1, top);
        drawDim(kOverlayDim);
    }
    drawScene(s, top);
}

void App::drawScreen(bool top)
{
    gfx_.setDepth(theme::depth::kBackground);
    drawBackdrop(gfx_, time_);
    gfx_.setDepth(0.0f);

    if (tr_.active && tr_.overlay) {
        // Overlay slides up from below while the scene underneath dims.
        Scene* moving = tr_.isPop ? tr_.from : stack_.back().get();
        size_t base = tr_.isPop ? stack_.size() - 1 : stack_.size() - 2;
        float p = smoothstep(std::min(1.0f, tr_.t));
        if (tr_.isPop) p = 1.0f - p;
        drawLayer(base, top);
        drawDim(kOverlayDim * p);
        C2D_ViewTranslate(0, (1.0f - p) * gfx_.height());
        drawScene(*moving, top);
        C2D_ViewReset();
    } else if (tr_.active) {
        // First half: the old scene zooms and fades out. Second half: the new
        // one zooms into place. Pushing zooms "inward", popping "outward".
        const bool firstHalf = tr_.t < 0.5f;
        const float local = smoothstep(firstHalf ? tr_.t * 2.0f : (tr_.t - 0.5f) * 2.0f);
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
        if (firstHalf) {
            // `from` is either the old top (push) or the popped scene (pop).
            if (!tr_.isPop && stack_.size() >= 2) drawLayer(stack_.size() - 2, top);
            else drawScene(*tr_.from, top);
        } else {
            drawLayer(stack_.size() - 1, top);
        }
        C2D_ViewReset();

        gfx_.setDepth(theme::depth::kBackground);
        drawBackdrop(gfx_, time_, veil);
        gfx_.setDepth(0.0f);
    } else if (!stack_.empty()) {
        drawLayer(stack_.size() - 1, top);
    }

    if (top) {
        Scene* titled = stack_.back().get();
        if (tr_.active && !tr_.overlay && tr_.t < 0.5f) titled = tr_.from;
        // Overlays keep the title of the scene they cover.
        for (size_t i = stack_.size(); titled->isOverlay() && i-- > 0;) titled = stack_[i].get();
        if (titled->showsStatusBar()) drawStatusBar(gfx_, titled->title(), status_);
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
