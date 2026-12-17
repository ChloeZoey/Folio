#include "scenes/DialogScene.hpp"

#include <3ds.h>
#include <algorithm>

#include "core/App.hpp"
#include "core/Sound.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {
constexpr float kSheetY = 70, kBtnY = 180, kBtnH = 40;
constexpr float kCancelX = 20, kConfirmX = 166, kBtnW = 134;
constexpr float kSoloX = 90, kSoloW = 140;
}

DialogScene::DialogScene(std::string title, std::string message, const char* confirmLabel,
                         const char* cancelLabel, Callback onClose, bool destructive)
    : title_(std::move(title)), message_(std::move(message)),
      confirm_(confirmLabel ? confirmLabel : "OK"), cancel_(cancelLabel ? cancelLabel : ""),
      hasCancel_(cancelLabel != nullptr), onClose_(std::move(onClose)), destructive_(destructive)
{
}

void DialogScene::close(App& app, bool confirmed)
{
    if (closed_) return;
    closed_ = true;
    sound::play(confirmed ? Sfx::Tap : Sfx::Close);
    app.pop();
    if (onClose_) onClose_(app, confirmed);
}

void DialogScene::update(App& app, const Input& in, float)
{
    const float cx = hasCancel_ ? kConfirmX : kSoloX;
    const float cw = hasCancel_ ? kBtnW : kSoloW;
    held_ = in.holdingIn(cx, kBtnY, cw, kBtnH) ? 1
          : (hasCancel_ && in.holdingIn(kCancelX, kBtnY, kBtnW, kBtnH)) ? 0 : -1;

    if (in.pressed(KEY_A) || in.tappedIn(cx, kBtnY, cw, kBtnH)) close(app, true);
    else if (in.pressed(KEY_B) || (hasCancel_ && in.tappedIn(kCancelX, kBtnY, kBtnW, kBtnH)))
        close(app, false);
}

void DialogScene::drawTop(Gfx&)
{
    // The scene underneath stays visible (dimmed by App).
}

void DialogScene::drawBottom(Gfx& g)
{
    const float W = Gfx::kBottomW;
    g.roundRect(0, kSheetY + 2, W, 240 - kSheetY + 20, 18, kShadow);
    g.roundRectV(0, kSheetY, W, 240 - kSheetY + 20, 18, ui(hex(0xFFFFFF, 0xF6)), ui(hex(0xEEF3F8, 0xF6)));
    g.roundRect(W * 0.5f - 18, kSheetY + 6, 36, 4, 2, inkA(0x24));

    // Title: one line, smaller if it's long, then two lines (the second
    // trimmed with an ellipsis) if it's longer still.
    const float maxW = W - 32;
    float ts = 0.68f;
    if (g.textWidth(title_.c_str(), ts) > maxW) ts = 0.56f;
    float ty = kSheetY + 18;
    if (g.textWidth(title_.c_str(), ts) <= maxW) {
        g.text(title_.c_str(), W * 0.5f, ty, ts, kInk, Align::Center);
        ty += g.lineHeight(ts);
    } else {
        // Break at the last space that leaves a first line that fits.
        size_t cut = std::string::npos;
        for (size_t sp = title_.find(' '); sp != std::string::npos; sp = title_.find(' ', sp + 1)) {
            if (g.textWidth(title_.substr(0, sp).c_str(), ts) > maxW) break;
            cut = sp;
        }
        if (cut == std::string::npos) {
            g.textFit(title_.c_str(), W * 0.5f, ty, maxW, ts, kInk, Align::Center);
            ty += g.lineHeight(ts);
        } else {
            g.text(title_.substr(0, cut).c_str(), W * 0.5f, ty, ts, kInk, Align::Center);
            ty += g.lineHeight(ts);
            g.textFit(title_.substr(cut + 1).c_str(), W * 0.5f, ty, maxW, ts, kInk, Align::Center);
            ty += g.lineHeight(ts);
        }
    }
    // The message follows (where it always was under a one-line title).
    const float my = std::max(kSheetY + 46, ty + 6);
    g.textWrapped(message_.c_str(), 24, my, 0.5f, kInkSoft, W - 48);

    const u32 accent = destructive_ ? kDanger : kAccentDeep;
    if (hasCancel_) {
        drawIconButton(g, kCancelX, kBtnY, kBtnW, kBtnH, IconId::Back, cancel_.c_str(),
                       held_ == 0, kInkSoft);
        drawButton(g, kConfirmX, kBtnY, kBtnW, kBtnH, confirm_.c_str(), held_ == 1, accent);
    } else {
        drawButton(g, kSoloX, kBtnY, kSoloW, kBtnH, confirm_.c_str(), held_ == 1, accent);
    }
}
