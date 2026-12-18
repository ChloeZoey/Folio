#include "apps/CreditsScene.hpp"

#include <3ds.h>
#include <cstdio>
#include <cstring>

#include "core/App.hpp"
#include "core/Credits.hpp"
#include "core/Input.hpp"
#include "core/Sound.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

using namespace theme;

namespace {
constexpr size_t kMaxLicense = 128 * 1024;
}

CreditsScene::CreditsScene()
{
    list_.setBounds(6, 38, 308, 178);
    list_.setRowHeight(36);
    list_.setCount((int)credits::all().size());
    list_.setSelectFirst(true);
    list_.setDpadOnly(true);   // the Circle Pad scrolls the license on top
}

void CreditsScene::selectLast() { list_.setSelected((int)credits::all().size() - 1); }

void CreditsScene::selectNamed(const char* prefix)
{
    const auto& all = credits::all();
    for (size_t i = 0; i < all.size(); i++)
        if (strncmp(all[i].name, prefix, strlen(prefix)) == 0) { list_.setSelected((int)i); return; }
}

// Only the selected entry's text is kept (Newlib's notices are ~80 KB).
void CreditsScene::loadLicense()
{
    const int sel = list_.selected();
    if (sel == loaded_) return;
    loaded_ = sel;
    text_.clear();
    const credits::Credit& c = credits::all()[sel];
    if (FILE* f = fopen(c.licenseFile, "rb")) {
        char buf[4096];
        size_t n;
        while ((n = fread(buf, 1, sizeof buf, f)) > 0 && text_.size() < kMaxLicense) text_.append(buf, n);
        fclose(f);
    }
    if (text_.empty()) text_ = "(The license text couldn't be read.)";
    // Tabs and carriage returns don't draw well; the font has no glyph for them.
    std::string clean;
    clean.reserve(text_.size());
    for (char ch : text_) {
        if (ch == '\r') continue;
        if (ch == '\t') { clean += "    "; continue; }
        clean += ch;
    }
    text_.swap(clean);
    scroll_.reset();
}

void CreditsScene::update(App& app, const Input& in, float dt)
{
    const bool backTap = back_.update(in);
    list_.update(in, dt, ListView::kBoth, false);
    scroll_.update(dt);
    loadLicense();
    if (in.pressed(KEY_B) || backTap) {
        sound::play(Sfx::Close);
        app.pop();
    }
}

void CreditsScene::drawTop(Gfx& g)
{
    const credits::Credit& c = credits::all()[list_.selected()];
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 28, 372, 204);
    g.setDepth(depth::kContent);

    float y = scroll_.begin(g, 28, 34, 348, 192);
    std::string head = c.name;
    if (*c.version) head += std::string("  ") + c.version;
    y = scroll_.text(g, head, 0 + 28, y, 340, 0.62f, kInk) + 2;
    y = scroll_.text(g, c.usedFor, 28, y, 340, 0.44f, kInkSoft) + 6;
    y = scroll_.text(g, std::string("License: ") + c.license, 28, y, 340, 0.46f, kAccentDeep);
    y = scroll_.text(g, c.copyright, 28, y, 340, 0.42f, kInkSoft);
    if (*c.url) y = scroll_.text(g, c.url, 28, y, 340, 0.42f, kInkSoft);
    y += 8;
    if (scroll_.visible(y, 1)) g.rect(28, y, 340, 1, inkA(0x20));
    y = scroll_.text(g, text_, 28, y + 8, 340, 0.4f, kInk);
    scroll_.end(g, y + 6);
}

void CreditsScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    g.text("Open-source credits", kBackRight + 6, 9, 0.55f, kInk);
    const int pressed = list_.pressedRow();
    list_.draw(g, [&](Gfx& g, int i, float x, float y, float w, float h, bool sel) {
        const credits::Credit& c = credits::all()[i];
        g.roundRect(x + 2, y + 2, w - 10, h - 4, 9,
                    sel ? ui(hex(0xFFFFFF, 0xF0)) : (i == pressed ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0x90))));
        g.textFit(c.name, x + 14, y + 4, w - 40, 0.5f, kInk);
        g.textFit(c.license, x + 14, y + 19, w - 40, 0.4f, kInkSoft);
    });
    drawHints(g, " Scroll the license    Back");
}
