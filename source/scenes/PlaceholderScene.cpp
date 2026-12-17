#include "scenes/PlaceholderScene.hpp"

#include <3ds.h>
#include <cstdio>

#include "core/App.hpp"
#include "core/Sound.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {
constexpr float kBackX = 90, kBackY = 180, kBackW = 140, kBackH = 40;
}

void PlaceholderScene::update(App& app, const Input& in, float)
{
    backHeld_ = in.holdingIn(kBackX, kBackY, kBackW, kBackH);
    if (in.pressed(KEY_B | KEY_START) || in.tappedIn(kBackX, kBackY, kBackW, kBackH)) {
        sound::play(Sfx::Close);
        app.pop();
    }
}

void PlaceholderScene::drawTop(Gfx& g)
{
    const u32 tint = info_.colorBottom;

    g.setDepth((depth::kContent + depth::kHero) * 0.5f);
    drawAppTile(g, info_.icon, 24, 34, 64, info_.colorTop, info_.colorBottom);

    g.setDepth(depth::kContent);
    g.text(info_.name, 104, 36, 1.0f, kInk);
    char phase[40];
    snprintf(phase, sizeof phase, "Arrives in Phase %d", info_.phase);
    g.roundRect(104, 70, g.textWidth(phase, 0.5f) + 20, 22, 11, fade(tint, 0.18f));
    g.text(phase, 114, 72, 0.5f, lerp(tint, kInk, 0.35f));

    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 112, 372, 116);
    g.setDepth(depth::kContent);
    g.text("PLANNED", 30, 120, 0.42f, kInkSoft);
    for (int i = 0; i < 4 && info_.features[i]; i++) {
        float y = 142 + i * 20;
        g.circle(36, y + 8, 3.5f, tint);
        g.text(info_.features[i], 48, y, 0.52f, kInk);
    }
}

void PlaceholderScene::drawBottom(Gfx& g)
{
    drawPanel(g, 12, 12, Gfx::kBottomW - 24, 150);
    drawAppTile(g, info_.icon, (Gfx::kBottomW - 56) * 0.5f, 24, 56, info_.colorTop, info_.colorBottom);
    g.textWrapped(info_.blurb, 30, 92, 0.5f, kInkSoft, Gfx::kBottomW - 60);
    g.text("This app is under construction.", Gfx::kBottomW * 0.5f, 138, 0.42f, kInkSoft, Align::Center);

    drawIconButton(g, kBackX, kBackY, kBackW, kBackH, IconId::Back, "Back", backHeld_, kAccentDeep);
}
