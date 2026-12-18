#include "apps/ListsScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <numeric>
#include <string>

#include "apps/ListStore.hpp"
#include "core/App.hpp"
#include "core/DebugOpen.hpp"
#include "core/Sound.hpp"
#include "apps/BeamScene.hpp"
#include "qr/QrShare.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "scenes/DialogScene.hpp"
#include "scenes/TextEditScene.hpp"
#include "ui/Focus.hpp"
#include "ui/Gfx.hpp"
#include "ui/Icons.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;
using listmath::Item;
using listmath::Row;

namespace {
constexpr float kPi = 3.14159265f;
const u32 kAccentLists = hex(0x3E5F9E);
constexpr int kColors = 8;
constexpr float kListY = 38, kListH = 160;
constexpr float kAddX = 8, kAddY = 204, kAddW = 304, kAddH = 30;

u32 listColor(int i)
{
    static const u32 k[kColors] = {hex(0xA8692E), hex(0x23A257), hex(0x2B72D2), hex(0xD1418F),
                                   hex(0xF0761C), hex(0x7D4ED3), hex(0x12A194), hex(0xDB4343)};
    return k[((i % kColors) + kColors) % kColors];
}

// A list's own icon, on the same 32-unit grid as ui/Icons.
void drawGlyph(Gfx& g, int icon, float cx, float cy, float size, u32 fg, u32 bg)
{
    const float u = size / 32.0f;
    const float ox = cx - 16 * u, oy = cy - 16 * u;
    auto X = [&](float v) { return ox + v * u; };
    auto Y = [&](float v) { return oy + v * u; };
    auto R = [&](float x, float y, float w, float h, u32 c) { g.rect(X(x), Y(y), w * u, h * u, c); };
    switch (icon) {
    case listmath::IconCart:
        g.line(X(2), Y(6), X(6.5f), Y(6), 2.6f * u, fg);
        g.line(X(6), Y(5.6f), X(10), Y(21), 2.6f * u, fg);
        g.tri(X(7), Y(9), X(28), Y(9), X(25), Y(19), fg);
        g.tri(X(7), Y(9), X(25), Y(19), X(10), Y(19), fg);
        R(9, 21, 16, 2.6f, fg);
        g.circle(X(12), Y(26.5f), 2.6f * u, fg);
        g.circle(X(23), Y(26.5f), 2.6f * u, fg);
        break;
    case listmath::IconBag:
        g.ring(X(16), Y(11), 3.4f * u, 5.6f * u, fg);
        g.roundRect(X(6), Y(11), 20 * u, 18 * u, 2.5f * u, fg);
        g.circle(X(12), Y(15), 1.3f * u, bg);
        g.circle(X(20), Y(15), 1.3f * u, bg);
        break;
    case listmath::IconSuitcase:
        R(12, 4, 8, 2, fg);
        R(12, 4, 2, 5, fg);
        R(18, 4, 2, 5, fg);
        g.roundRect(X(4), Y(8), 24 * u, 19 * u, 3 * u, fg);
        R(9, 8, 2, 19, bg);
        R(21, 8, 2, 19, bg);
        R(8, 27, 3, 2, fg);   // wheels
        R(21, 27, 3, 2, fg);
        break;
    case listmath::IconGift:
        g.tri(X(16), Y(9), X(8), Y(3), X(8), Y(9), fg);   // bow
        g.tri(X(16), Y(9), X(24), Y(3), X(24), Y(9), fg);
        R(4, 9, 24, 6, fg);   // lid
        R(6, 16, 20, 13, fg);
        R(15, 9, 2, 20, bg);   // ribbon
        break;
    case listmath::IconStar: {
        const float c = 16, cyc = 17;
        for (int k = 0; k < 10; k++) {
            const float a0 = -kPi / 2 + k * kPi / 5, a1 = a0 + kPi / 5;
            const float r0 = k % 2 ? 5.5f : 13.5f, r1 = k % 2 ? 13.5f : 5.5f;
            g.tri(X(c), Y(cyc), X(c + cosf(a0) * r0), Y(cyc + sinf(a0) * r0), X(c + cosf(a1) * r1),
                  Y(cyc + sinf(a1) * r1), fg);
        }
        break;
    }
    case listmath::IconHome:
        g.tri(X(2.5f), Y(16), X(29.5f), Y(16), X(16), Y(4), fg);
        R(7, 15, 18, 13, fg);
        R(14, 20, 4, 8, bg);   // door
        break;
    case listmath::IconHeart:
        g.circle(X(11), Y(12), 6.5f * u, fg);
        g.circle(X(21), Y(12), 6.5f * u, fg);
        g.tri(X(4.8f), Y(14.5f), X(27.2f), Y(14.5f), X(16), Y(27), fg);
        break;
    default:   // a plain list: bullets and lines
        for (int i = 0; i < 3; i++) {
            const float y = 8 + i * 7.5f;
            g.circle(X(7), Y(y + 1.5f), 2 * u, fg);
            R(12, y, i == 2 ? 11 : 16, 3, fg);
        }
        break;
    }
}

void drawTile(Gfx& g, const CheckList& l, float x, float y, float size)
{
    const u32 c = listColor(l.color);
    g.roundRect(x, y + size * 0.05f, size, size, size * 0.26f, kShadow);
    g.roundRectV(x, y, size, size, size * 0.26f, lerp(c, kWhite, 0.25f), c);
    drawGlyph(g, l.icon, x + size * 0.5f, y + size * 0.5f, size * 0.72f, kWhite, c);
}

void drawCheckbox(Gfx& g, float x, float y, float s, bool checked, u32 accent)
{
    if (checked) {
        g.roundRect(x, y, s, s, s * 0.28f, accent);
        g.line(x + s * 0.22f, y + s * 0.52f, x + s * 0.42f, y + s * 0.72f, s * 0.12f, kWhite);
        g.line(x + s * 0.42f, y + s * 0.72f, x + s * 0.78f, y + s * 0.3f, s * 0.12f, kWhite);
    } else {
        g.roundRect(x, y, s, s, s * 0.28f, fade(accent, 0.6f));
        g.roundRect(x + 2, y + 2, s - 4, s - 4, s * 0.28f - 1.5f, ui(hex(0xFFFFFF)));
    }
}

// "2×" before an item's text. Returns the width used (0 without a quantity).
float drawQty(Gfx& g, int qty, float x, float y, float h, float scale, u32 color)
{
    if (qty <= 1) return 0;
    char buf[16];
    snprintf(buf, sizeof buf, "%d\xC3\x97", qty);
    const float w = g.textWidth(buf, scale) + 8;
    g.roundRect(x, y + (h - g.lineHeight(scale) - 2) * 0.5f, w, g.lineHeight(scale) + 2, 5, fade(color, 0.18f));
    g.text(buf, x + 4, y + (h - g.lineHeight(scale)) * 0.5f, scale, lerp(color, kInk, 0.3f));
    return w + 5;
}

// A progress arc from 12 o'clock, clockwise; t = 0..1.
void drawArc(Gfx& g, float cx, float cy, float r, float width, float t, u32 color)
{
    if (t <= 0) return;
    if (t >= 1) { g.ring(cx, cy, r - width * 0.5f, r + width * 0.5f, color, 48); return; }
    const int n = std::max(2, (int)(64 * t));
    const float a0 = -kPi / 2;
    float px = cx + cosf(a0) * r, py = cy + sinf(a0) * r;
    g.circle(px, py, width * 0.5f, color);
    for (int k = 1; k <= n; k++) {
        const float a = a0 + 2 * kPi * t * k / n;
        const float nx = cx + cosf(a) * r, ny = cy + sinf(a) * r;
        g.line(px, py, nx, ny, width, color);
        g.circle(nx, ny, width * 0.5f, color);
        px = nx;
        py = ny;
    }
}

std::string progressText(const CheckList& l)
{
    const int n = (int)l.items.size(), done = listmath::doneCount(l.items);
    if (n == 0) return "Empty";
    if (done == n) return n == 1 ? "Done" : "All " + std::to_string(n) + " checked";
    return std::to_string(done) + " of " + std::to_string(n) + " checked";
}

int indexOf(int id)
{
    const auto& v = lists::all();
    for (int i = 0; i < (int)v.size(); i++)
        if (v[i].id == id) return i;
    return -1;
}

// Starter lists for "New list".
struct Starter { const char* name; int icon; int color; const char* items; };
const Starter kStarters[] = {
    {"Groceries", listmath::IconCart, 1,
     "Milk\nEggs\nBread\nButter\nCheese\nApples\nBananas\nTomatoes\nOnions\nPasta\nRice\nCoffee"},
    {"Packing", listmath::IconSuitcase, 2,
     "Passport\nTickets\nPhone charger\nToothbrush\nToothpaste\nShampoo\nSocks\nUnderwear\nT-shirts\nPajamas\n"
     "Sunglasses\nA good book"},
    {"Party", listmath::IconStar, 3,
     "Invitations\nSnacks\nDrinks\nIce\nCake\nCandles\nPlates and cups\nNapkins\nBalloons\nPlaylist"},
};
constexpr int kStarterCount = sizeof kStarters / sizeof kStarters[0];

CheckList fromStarter(int s)
{
    CheckList l;
    l.id = lists::newId();
    l.name = kStarters[s].name;
    l.icon = kStarters[s].icon;
    l.color = kStarters[s].color;
    const std::string all = kStarters[s].items;
    size_t at = 0;
    while (at <= all.size()) {
        size_t nl = all.find('\n', at);
        if (nl == std::string::npos) nl = all.size();
        Item x;
        x.id = (int)l.items.size() + 1;
        x.text = all.substr(at, nl - at);
        l.items.push_back(x);
        at = nl + 1;
    }
    return l;
}

// The menu for a whole list (overview: Y on a list; inside: SELECT or Menu).
enum class ListAct { Open, Edit, Uncheck, Clear, HideDone, Up, Down, Beam, ShowQr, Delete };
using ListActFn = std::function<void(App&, ListAct)>;

void listMenu(App& app, int id, bool overview, ListActFn after)
{
    const CheckList* l = lists::find(id);
    if (!l) return;
    const int index = indexOf(id), total = (int)lists::all().size();
    const int done = listmath::doneCount(l->items);
    std::vector<std::string> labels;
    std::vector<ListAct> acts;
    auto add = [&](const std::string& s, ListAct a) { labels.push_back(s); acts.push_back(a); };
    if (overview) add("Open", ListAct::Open);
    add("Rename, icon and color", ListAct::Edit);
    if (done) add("Uncheck all", ListAct::Uncheck);
    if (done) add("Clear checked items", ListAct::Clear);
    add(l->hideDone ? "Show checked items" : "Hide checked items", ListAct::HideDone);
    if (overview && index > 0) add("Move up", ListAct::Up);
    if (overview && index + 1 < total) add("Move down", ListAct::Down);
    add("Beam\u2026", ListAct::Beam);
    add("Show as QR code", ListAct::ShowQr);
    add("!Delete list", ListAct::Delete);
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>(l->name.empty() ? "List" : l->name, labels,
        [id, acts, after](App& a, int choice) {
            if (choice < 0 || choice >= (int)acts.size()) return;
            CheckList* x = lists::find(id);
            if (!x) return;
            const ListAct act = acts[choice];
            const int n = listmath::doneCount(x->items);
            const std::string count = std::to_string(n) + (n == 1 ? " checked item" : " checked items");
            switch (act) {
            case ListAct::Edit: a.push(std::make_unique<ListEditScene>(id)); return;
            case ListAct::HideDone:
                x->hideDone = !x->hideDone;
                lists::save();
                sound::play(Sfx::Toggle);
                after(a, act);
                return;
            case ListAct::Uncheck:
                a.push(std::make_unique<DialogScene>("Uncheck all?",
                    "The " + count + " in \"" + x->name + "\" go back on the list, ready to use again.", "Uncheck", "Cancel",
                    [id, after](App& b, bool ok) {
                        CheckList* y = lists::find(id);
                        if (!ok || !y) return;
                        listmath::uncheckAll(y->items);
                        lists::save();
                        sound::play(Sfx::Toggle);
                        after(b, ListAct::Uncheck);
                    }));
                return;
            case ListAct::Clear:
                a.push(std::make_unique<DialogScene>("Clear checked items?",
                    "The " + count + " in \"" + x->name + "\" will be removed.", "Clear", "Cancel",
                    [id, after](App& b, bool ok) {
                        CheckList* y = lists::find(id);
                        if (!ok || !y) return;
                        listmath::clearChecked(y->items);
                        lists::save();
                        after(b, ListAct::Clear);
                    }, true));
                return;
            case ListAct::ShowQr: qrshare::show(a, qrshare::fromList(*x)); return;
            case ListAct::Beam: {
                beam::Item it;
                it.kind = beam::Kind::List;
                it.list = *x;
                beamui::sendSheet(a, it);
                return;
            }
            case ListAct::Delete:
                a.push(std::make_unique<DialogScene>("Delete list?",
                    "\"" + x->name + "\" and its " + std::to_string(x->items.size()) +
                        (x->items.size() == 1 ? " item" : " items") + " will be removed.",
                    "Delete", "Cancel", [id, after](App& b, bool ok) {
                        if (!ok) return;
                        auto& v = lists::all();
                        v.erase(std::remove_if(v.begin(), v.end(), [id](const CheckList& k) { return k.id == id; }), v.end());
                        lists::save();
                        after(b, ListAct::Delete);
                    }, true));
                return;
            default: after(a, act); return;
            }
        }));
}

// The overview's top screen (and the list editor's): a list and its items.
void drawListPreview(Gfx& g, const CheckList& l, TopScroll& scroll)
{
    const u32 color = listColor(l.color);
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 28, 372, 204);
    g.setDepth(depth::kHero);
    drawTile(g, l, 28, 38, 46);
    g.setDepth(depth::kContent);
    g.textFit(l.name.empty() ? "Untitled list" : l.name.c_str(), 86, 40, 190, 0.7f, l.name.empty() ? kInkSoft : kInk);
    g.text(progressText(l).c_str(), 86, 66, 0.45f, kInkSoft);

    const int n = (int)l.items.size(), done = listmath::doneCount(l.items);
    if (n > 0) {
        constexpr float bx = 290, bw = 82, by = 58;
        char pct[16];
        snprintf(pct, sizeof pct, "%d%%", done * 100 / n);
        g.text(pct, bx + bw, 38, 0.5f, done == n ? lerp(color, kInk, 0.2f) : kInkSoft, Align::Right);
        g.roundRect(bx, by, bw, 8, 4, fade(color, 0.18f));
        if (done) g.roundRect(bx, by, std::max(8.0f, bw * done / n), 8, 4, color);
    }
    g.rect(24, 92, 352, 1, inkA(0x18));

    scroll.follow(l.id);
    if (n == 0) {
        g.text("No items yet", 200, 140, 0.5f, kInkSoft, Align::Center);
        return;
    }
    constexpr float kRow = 20;
    float y = scroll.begin(g, 22, 96, 360, 130) + 2;
    // Open items first, then the checked ones, as the list shows them.
    for (int pass = 0; pass < 2; pass++) {
        for (const Item& x : l.items) {
            if (x.done != (pass == 1)) continue;
            if (scroll.visible(y, kRow)) {
                drawCheckbox(g, 30, y + 4, 12, x.done, color);
                float tx = 50;
                tx += drawQty(g, x.qty, tx, y, kRow, 0.42f, color);
                const float w = g.textFit(x.text.c_str(), tx, y + (kRow - g.lineHeight(0.48f)) * 0.5f, 360 - tx, 0.48f,
                                          x.done ? kInkSoft : kInk);
                if (x.done) g.rect(tx, y + kRow * 0.5f, w, 1.2f, kInkSoft);
            }
            y += kRow;
        }
    }
    scroll.end(g, y + 2);
}

// One item row of a list (also the row being dragged).
enum RowLook { Normal, Selected, Pressed, Lifted, Hole };
void drawItemRow(Gfx& g, const Item& x, u32 color, float rx, float ry, float rw, float rh, RowLook look)
{
    if (look == Hole) {
        g.roundRect(rx + 2, ry + 2, rw - 10, rh - 4, 10, fade(color, 0.14f));
        return;
    }
    if (look == Lifted) {
        g.roundRect(rx + 2, ry + 5, rw - 10, rh - 4, 10, kShadow);
        g.roundRect(rx + 1, ry + 1, rw - 8, rh - 2, 11, color);
    }
    const u32 face = look == Selected || look == Lifted ? ui(hex(0xFFFFFF, 0xF0))
                   : look == Pressed ? ui(hex(0xFFFFFF, 0xC0)) : ui(hex(0xFFFFFF, 0x90));
    g.roundRect(rx + 2, ry + 2, rw - 10, rh - 4, 10, face);
    drawCheckbox(g, rx + 12, ry + (rh - 20) * 0.5f, 20, x.done, color);
    float tx = rx + 42;
    tx += drawQty(g, x.qty, tx, ry, rh, 0.45f, color);
    const float right = rx + rw - 8 - (x.done ? 6 : 34);
    const float tw = g.textFit(x.text.c_str(), tx, ry + (rh - g.lineHeight(0.52f)) * 0.5f, right - tx, 0.52f,
                               x.done ? kInkSoft : kInk);
    if (x.done) g.rect(tx, ry + rh * 0.5f, tw, 1.2f, kInkSoft);
    if (!x.done) {   // the drag handle
        const float hx = rx + rw - 34, hy = ry + rh * 0.5f;
        const u32 c = look == Lifted ? color : inkA(0x50);
        for (int k = -1; k <= 1; k++) g.roundRect(hx, hy + k * 5 - 1, 16, 2.5f, 1.2f, c);
    }
}
} // namespace

// ================================================================ ListsScene

namespace {
constexpr float kOvRowH = 44;
}

ListsScene::ListsScene()
{
    list_.setBounds(6, kListY, 308, kListH);
    list_.setRowHeight(kOvRowH);
    list_.setSelectFirst(true);
    list_.setDpadOnly(true);   // the Circle Pad scrolls the items on top
    if (debugDemo() && lists::all().empty()) {   // screenshots: sample lists, not saved
        for (int s = 0; s < kStarterCount; s++) {
            CheckList l = fromStarter(s);
            for (size_t i = 0; i < l.items.size(); i++) l.items[i].done = s == 1 ? i % 3 != 2 : (i % 4 == 1);
            if (s == 0) { l.items[1].qty = 12; l.items[5].qty = 6; }
            lists::all().push_back(l);
        }
    }
    list_.setCount(count());
}

int ListsScene::count() { return (int)lists::all().size(); }

void ListsScene::onResume(App&)
{
    list_.setCount(count());
    if (fromList_) {
        const CheckList* l = lists::mostRecent();
        if (l) list_.setSelected(indexOf(l->id));
        fromList_ = false;
    }
}

void ListsScene::open(App& app, int index)
{
    if (index < 0 || index >= count()) return;
    fromList_ = true;
    sound::play(Sfx::Open);
    app.push(std::make_unique<ListScene>(lists::all()[index].id));
}

void ListsScene::openRecent(App& app)
{
    const CheckList* l = lists::mostRecent();
    if (!l) { newList(app); return; }
    const int i = indexOf(l->id);
    list_.setSelected(i);
    open(app, i);
}

void ListsScene::newList(App& app)
{
    std::vector<std::string> labels = {"Blank list"};
    for (const Starter& s : kStarters) {
        int n = 1;
        for (const char* p = s.items; *p; p++) n += *p == '\n';
        labels.push_back(std::string(s.name) + " (" + std::to_string(n) + " starter items)");
    }
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>("New list", labels, [this](App& a, int choice) {
        if (choice == 0) createBlank(a);
        else if (choice > 0) createFrom(a, choice - 1);
    }));
}

void ListsScene::createBlank(App& app)
{
    app.push(std::make_unique<TextEditScene>("New list", "", TextEditScene::SingleLine, 40,
        [this](App& a, bool saved, const std::string& text) {
            if (!saved || text.empty()) return;
            CheckList l;
            l.id = lists::newId();
            l.name = text;
            l.color = count() % kColors;
            l.icon = listmath::guessIcon(text);
            lists::all().push_back(l);
            lists::save();
            list_.setCount(count());
            list_.setSelected(count() - 1);
            // Straight in, with the editor open for the first item.
            fromList_ = true;
            auto scene = std::make_unique<ListScene>(l.id);
            ListScene* raw = scene.get();
            a.push(std::move(scene));
            raw->addItems(a);
        }));
}

void ListsScene::createFrom(App& app, int starter)
{
    lists::all().push_back(fromStarter(starter));
    lists::save();
    list_.setCount(count());
    list_.setSelected(count() - 1);
    open(app, count() - 1);
}

void ListsScene::menu(App& app, int index)
{
    if (index < 0 || index >= count()) return;
    const int id = lists::all()[index].id;
    listMenu(app, id, true, [this, id](App& a, ListAct act) {
        const int i = indexOf(id);
        if (act == ListAct::Open) { open(a, i); return; }
        if ((act == ListAct::Up || act == ListAct::Down) && i >= 0) {
            const int to = i + (act == ListAct::Up ? -1 : 1);
            auto& v = lists::all();
            if (to < 0 || to >= (int)v.size()) return;
            std::swap(v[i], v[to]);
            lists::save();
            list_.setSelected(to);
            sound::play(Sfx::Tap);
        }
        list_.setCount(count());
    });
}

void ListsScene::update(App& app, const Input& in, float dt)
{
    const bool backTap = back_.update(in);
    top_.update(dt);
    const int picked = list_.update(in, dt);
    if (picked >= 0 && picked < count()) { open(app, picked); return; }
    if (list_.longPressed() >= 0 && list_.longPressed() < count()) { menu(app, list_.longPressed()); return; }
    const int sel = count() ? std::min(list_.selected(), count() - 1) : -1;
    if (in.pressed(KEY_Y) && sel >= 0) { menu(app, sel); return; }

    held_ = in.holdingIn(kAddX, kAddY, kAddW, kAddH) ? 0 : -1;
    if (in.pressed(KEY_X) || in.tappedIn(kAddX, kAddY, kAddW, kAddH)) {
        newList(app);
    } else if (in.pressed(KEY_B) || backTap) {
        sound::play(Sfx::Close);
        app.pop();
    }
}

void ListsScene::drawTop(Gfx& g)
{
    const auto& v = lists::all();
    if (v.empty()) {
        g.setDepth(depth::kPanel);
        drawPanel(g, 14, 28, 372, 204);
        g.setDepth(depth::kHero);
        drawIcon(g, IconId::Lists, 200, 96, 48, kAccentLists, ui(kWhite));   // the panel's surface
        g.setDepth(depth::kContent);
        g.text("Groceries, packing, anything", 200, 136, 0.55f, kInk, Align::Center);
        g.text("Check things off as you go; reuse a list any time", 200, 160, 0.45f, kInkSoft, Align::Center);
        float x = 200 - (promptWidth(g, "", "or tap + New list", 0.45f)) * 0.5f;
        drawPrompt(g, x, 194, "", "or tap + New list", kInkSoft, 0.45f);
        return;
    }
    drawListPreview(g, v[std::min(list_.selected(), (int)v.size() - 1)], top_);
}

void ListsScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    const auto& v = lists::all();
    char head[32];
    snprintf(head, sizeof head, v.size() == 1 ? "1 list" : "%d lists", (int)v.size());
    float headW = 314 - kBackRight - 8;
    if (!v.empty()) {
        float x = 314 - promptWidth(g, "", "Open", 0.4f) - 8 - promptWidth(g, "", "Options", 0.4f);
        headW = x - kBackRight - 16;
        x += drawPrompt(g, x, 13, "", "Open", kInkSoft, 0.4f) + 8;
        drawPrompt(g, x, 13, "", "Options", kInkSoft, 0.4f);
    }
    g.textFit(head, kBackRight + 8, 12, headW, 0.5f, kInkSoft);

    if (v.empty()) {
        drawEmptyState(g, 160, kListY + kListH * 0.5f, "No lists yet", "Tap + New list to make one");
    } else {
        const int pressed = list_.pressedRow();
        list_.draw(g, [&](Gfx& g, int i, float x, float y, float w, float h, bool sel) {
            const CheckList& l = v[i];
            const u32 color = listColor(l.color);
            g.roundRect(x + 2, y + 2, w - 10, h - 4, 10,
                        sel ? ui(hex(0xFFFFFF, 0xF0)) : (i == pressed ? ui(hex(0xFFFFFF, 0xC0)) : ui(hex(0xFFFFFF, 0x90))));
            drawTile(g, l, x + 9, y + 7, 30);
            const int n = (int)l.items.size(), done = listmath::doneCount(l.items);
            constexpr float barW = 58;
            const float textW = w - 8 - 48 - barW - 16;
            g.textFit(l.name.empty() ? "Untitled" : l.name.c_str(), x + 48, y + 4, textW, 0.52f, kInk);
            g.textFit(progressText(l).c_str(), x + 48, y + 23, textW, 0.4f,
                      n && done == n ? lerp(color, kInk, 0.3f) : kInkSoft);
            const float bx = x + w - 14 - barW;
            if (n) {
                char frac[16];
                snprintf(frac, sizeof frac, "%d/%d", done, n);
                g.text(frac, bx + barW, y + 6, 0.4f, kInkSoft, Align::Right);
                g.roundRect(bx, y + 26, barW, 6, 3, fade(color, 0.18f));
                if (done) g.roundRect(bx, y + 26, std::max(6.0f, barW * done / n), 6, 3, color);
            }
        });
    }
    drawButton(g, kAddX, kAddY, kAddW, kAddH, "+  New list", held_ == 0, kAccentLists);
}

// ================================================================= ListScene

namespace {
constexpr float kRowH = 34;
constexpr float kCheckW = 42;            // a tap left of this checks
constexpr float kHandleX = 6 + 308 - 46; // a touch right of this drags
constexpr float kItemAddW = 226, kMenuX = 240, kMenuW = 72;
constexpr float kSinkSeconds = 0.45f;
}

ListScene::ListScene(int listId) : id_(listId)
{
    list_.setBounds(6, kListY, 308, kListH);
    list_.setRowHeight(kRowH);
    list_.setSelectFirst(true);
    list_.setDpadOnly(true);   // the Circle Pad scrolls what's left, on top
    lists::markUsed(id_);
    refresh();
}

const char* ListScene::title() const
{
    const CheckList* l = lists::find(id_);
    return l && !l->name.empty() ? l->name.c_str() : "List";
}

void ListScene::refresh()
{
    const CheckList* l = lists::find(id_);
    if (!l) { rows_.clear(); list_.setCount(0); return; }
    rows_ = listmath::rows(l->items, l->doneCollapsed, l->hideDone, sinkId_);
    list_.setCount((int)rows_.size());
}

void ListScene::finishSink()
{
    if (!sinkId_) return;
    sinkId_ = 0;
    sinkT_ = 0;
    refresh();
}

int ListScene::selectedItemId() const
{
    const CheckList* l = lists::find(id_);
    if (!l || rows_.empty()) return -1;
    const Row& r = rows_[std::min(list_.selected(), (int)rows_.size() - 1)];
    return r.kind == Row::ItemRow ? l->items[r.item].id : -1;
}

int ListScene::openPos(int itemId) const
{
    const CheckList* l = lists::find(id_);
    if (!l) return -1;
    int pos = 0;
    for (const Item& x : l->items) {
        if (x.id == itemId) return x.done ? -1 : pos;
        if (!x.done) pos++;
    }
    return -1;
}

void ListScene::selectItem(int itemId)
{
    const CheckList* l = lists::find(id_);
    if (!l) return;
    for (int i = 0; i < (int)rows_.size(); i++)
        if (rows_[i].kind == Row::ItemRow && l->items[rows_[i].item].id == itemId) { list_.setSelected(i); return; }
}

void ListScene::toggle(App& app, int itemId)
{
    (void)app;
    finishSink();
    CheckList* l = lists::find(id_);
    if (!l) return;
    for (Item& x : l->items) {
        if (x.id != itemId) continue;
        x.done = !x.done;
        lists::save();
        if (x.done) {
            sound::play(Sfx::Success);
            sinkId_ = itemId;   // shows its tick where it was, then sinks to Done
            sinkT_ = kSinkSeconds;
            if (listmath::openCount(l->items) == 0) flash_ = 1.5f;
        } else {
            sound::play(Sfx::Toggle);
        }
        break;
    }
    refresh();
}

void ListScene::addItems(App& app)
{
    finishSink();
    const CheckList* l = lists::find(id_);
    if (!l) return;
    std::string title = added_ == 0 ? "Add to " + (l->name.empty() ? std::string("list") : l->name)
                                    : "Added " + std::to_string(added_) + ". Next item?";
    if (added_ == 0) sound::play(Sfx::Open);
    app.push(std::make_unique<TextEditScene>(title, "", TextEditScene::SingleLine, 80,
        [this](App& a, bool saved, const std::string& text) {
            CheckList* x = lists::find(id_);
            if (!saved || text.empty() || !x) { added_ = 0; return; }
            Item it;
            it.id = listmath::nextId(x->items);
            it.text = listmath::parseQty(text, it.qty);
            x->items.push_back(it);
            lists::save();
            added_++;
            refresh();
            selectItem(it.id);
            addItems(a);   // and straight on to the next one; Cancel ends the run
        }));
}

void ListScene::editItem(App& app, int itemId)
{
    const CheckList* l = lists::find(id_);
    if (!l) return;
    for (const Item& x : l->items) {
        if (x.id != itemId) continue;
        sound::play(Sfx::Open);
        app.push(std::make_unique<TextEditScene>("Item", listmath::withQty(x.text, x.qty), TextEditScene::SingleLine, 80,
            [this, itemId](App&, bool saved, const std::string& text) {
                CheckList* y = lists::find(id_);
                if (!saved || text.empty() || !y) return;
                for (Item& z : y->items)
                    if (z.id == itemId) z.text = listmath::parseQty(text, z.qty);
                lists::save();
                refresh();
            }));
        return;
    }
}

void ListScene::itemMenu(App& app, int itemId)
{
    finishSink();
    const CheckList* l = lists::find(id_);
    if (!l) return;
    const Item* it = nullptr;
    for (const Item& x : l->items)
        if (x.id == itemId) it = &x;
    if (!it) return;
    const int pos = openPos(itemId), open = listmath::openCount(l->items);
    enum { Check, Edit, Qty, Up, Down, Carry, Delete };
    std::vector<std::string> labels;
    std::vector<int> acts;
    auto add = [&](const std::string& s, int a) { labels.push_back(s); acts.push_back(a); };
    add(it->done ? "Uncheck" : "Check off", Check);
    add("Edit", Edit);
    add(it->qty > 1 ? "Quantity: " + std::to_string(it->qty) : "Quantity", Qty);
    if (pos > 0) add("Move up", Up);
    if (pos >= 0 && pos + 1 < open) add("Move down", Down);
    if (pos >= 0 && open > 1) add("Move with the D-Pad", Carry);
    add("!Delete", Delete);
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>(it->text, labels, [this, itemId, acts](App& a, int choice) {
        if (choice < 0 || choice >= (int)acts.size()) return;
        CheckList* x = lists::find(id_);
        if (!x) return;
        Item* item = nullptr;
        for (Item& k : x->items)
            if (k.id == itemId) item = &k;
        if (!item) return;
        switch (acts[choice]) {
        case Check: toggle(a, itemId); break;
        case Edit: editItem(a, itemId); break;
        case Qty: {
            static const int kQty[] = {0, 2, 3, 4, 5, 6, 8, 10, 12};
            std::vector<std::string> q = {"None"};
            int current = item->qty <= 1 ? 0 : -1;
            for (int k = 1; k < 9; k++) {
                q.push_back(std::to_string(kQty[k]));
                if (kQty[k] == item->qty) current = k;
            }
            a.push(std::make_unique<ActionSheetScene>("Quantity", q, current, [this, itemId](App&, int pick) {
                CheckList* y = lists::find(id_);
                if (pick < 0 || !y) return;
                for (Item& z : y->items)
                    if (z.id == itemId) z.qty = kQty[pick];
                lists::save();
                refresh();
            }));
            break;
        }
        case Up:
        case Down: {
            const int from = openPos(itemId);
            listmath::moveOpen(x->items, from, from + (acts[choice] == Up ? -1 : 1));
            lists::save();
            refresh();
            selectItem(itemId);
            sound::play(Sfx::Tap);
            break;
        }
        case Carry: pickUp(itemId); break;
        default:
            a.push(std::make_unique<DialogScene>("Delete item?", "\"" + item->text + "\" will be removed from the list.",
                "Delete", "Cancel", [this, itemId](App&, bool ok) {
                    CheckList* y = lists::find(id_);
                    if (!ok || !y) return;
                    y->items.erase(std::remove_if(y->items.begin(), y->items.end(),
                                                  [itemId](const Item& k) { return k.id == itemId; }), y->items.end());
                    lists::save();
                    refresh();
                }, true));
        }
    }));
}

void ListScene::switchList(int by)
{
    const auto& v = lists::all();
    const int i = indexOf(id_), n = (int)v.size();
    if (n < 2 || i < 0) return;
    finishSink();
    id_ = v[(i + by + n) % n].id;
    lists::markUsed(id_);
    flash_ = 0;
    refresh();
    list_.setSelected(0);
    top_.reset();
    sound::play(Sfx::Toggle);
}

void ListScene::pickUp(int itemId)
{
    finishSink();
    const int pos = openPos(itemId);
    if (pos < 0) return;
    carryId_ = itemId;
    carryOrigin_ = pos;
    selectItem(itemId);
    sound::play(Sfx::Tap);
}

void ListScene::drop(bool putBack)
{
    CheckList* l = lists::find(id_);
    const int id = carryId_;
    carryId_ = 0;
    if (!l) return;
    if (putBack) listmath::moveOpen(l->items, openPos(id), carryOrigin_);
    lists::save();
    refresh();
    selectItem(id);
    sound::play(putBack ? Sfx::Close : Sfx::Tap);
}

void ListScene::update(App& app, const Input& in, float dt)
{
    const bool backTap = back_.update(in);
    CheckList* l = lists::find(id_);
    if (!l) { app.pop(); return; }   // deleted from its menu or editor
    top_.update(dt);
    if (flash_ > 0) flash_ -= dt;
    if (sinkId_ && (sinkT_ -= dt) <= 0) finishSink();

    // Carrying an item with the buttons: the D-pad moves it, A drops it.
    if (carryId_ || dragId_) list_.update(in, dt, 0);   // no input, but the view keeps easing
    if (carryId_) {
        const int pos = openPos(carryId_);
        int by = 0;
        if (in.repeated(KEY_DUP)) by = -1;
        if (in.repeated(KEY_DDOWN)) by = 1;
        if (by && pos >= 0 && listmath::moveOpen(l->items, pos, pos + by) != pos) {
            refresh();
            selectItem(carryId_);
            sound::play(Sfx::Tap);
        }
        if (in.pressed(KEY_A) || in.tap) drop(false);
        else if (in.pressed(KEY_B) || backTap) drop(true);
        return;
    }

    // Dragging an item by its handle.
    if (!dragId_ && in.touchDown && in.x >= kHandleX && in.touchIn(6, kListY, 308, kListH)) {
        finishSink();
        const int r = list_.rowAt(in.x, in.y);
        if (r >= 0 && rows_[r].kind == Row::ItemRow && !l->items[rows_[r].item].done && listmath::openCount(l->items) > 1) {
            dragId_ = l->items[rows_[r].item].id;
            dragFrom_ = dragTo_ = openPos(dragId_);
            dragY_ = in.y;
            list_.setSelected(r, false);
            sound::play(Sfx::Tap);
        }
    }
    if (dragId_) {
        if (in.touching) {
            dragY_ = std::clamp((float)in.y, kListY, kListY + kListH);
            if (in.y < kListY + 16) list_.scrollBy(-180 * dt);
            else if (in.y > kListY + kListH - 16) list_.scrollBy(180 * dt);
            const int r = list_.rowAt(160, std::clamp((float)in.y, kListY, kListY + kListH - 1));
            if (r >= 0) dragTo_ = std::min(r, listmath::openCount(l->items) - 1);
        } else {
            const int id = dragId_;
            dragId_ = 0;
            if (dragTo_ != dragFrom_) {
                listmath::moveOpen(l->items, dragFrom_, dragTo_);
                lists::save();
            }
            sound::play(Sfx::Tap);
            refresh();
            selectItem(id);
        }
        return;
    }

    // A tap on a checkbox checks; a tap on the Done header folds it.
    int checkRow = -1, headerRow = -1;
    if (in.tap) {
        const int r = list_.rowAt(in.x, in.y);
        if (r >= 0 && r == list_.rowAt(in.startX, in.startY)) {
            if (rows_[r].kind == Row::DoneHeader) headerRow = r;
            else if (in.startX < 6 + kCheckW && in.x < 6 + kCheckW) checkRow = r;
        }
    }
    const int picked = list_.update(in, dt, ListView::kBoth, false);   // A checks, below
    auto foldDone = [&]() {
        finishSink();
        l->doneCollapsed = !l->doneCollapsed;
        lists::save();
        refresh();
        sound::play(Sfx::Toggle);
    };
    if (checkRow >= 0) {
        list_.setSelected(checkRow, false);
        toggle(app, l->items[rows_[checkRow].item].id);
        return;
    }
    if (headerRow >= 0) { list_.setSelected(headerRow, false); foldDone(); return; }
    if (picked >= 0 && picked < (int)rows_.size() && rows_[picked].kind == Row::ItemRow) {
        editItem(app, l->items[rows_[picked].item].id);
        return;
    }
    const int lp = list_.longPressed();
    if (lp >= 0 && lp < (int)rows_.size()) {
        if (rows_[lp].kind == Row::ItemRow) itemMenu(app, l->items[rows_[lp].item].id);
        else listMenu(app, id_, false, [this](App& a, ListAct act) { if (act == ListAct::Delete) a.pop(); else refresh(); });
        return;
    }
    if (in.pressed(KEY_A)) finishSink();   // A, A, A checks one item after another
    const int sel = selectedItemId();
    const bool onHeader = !rows_.empty() && sel < 0;
    if (sel != lastSel_) {   // keep it in view on top, where only open items are listed
        lastSel_ = sel;
        int k = 0;
        for (const Item& x : l->items) {
            if (x.id == sel) { top_.show(k * 21.0f, k * 21.0f + 25); break; }
            if (!x.done || x.id == sinkId_) k++;
        }
    }
    if (in.pressed(KEY_Y) && sel > 0) { itemMenu(app, sel); return; }
    if (in.pressed(KEY_A)) {
        if (sel > 0) toggle(app, sel);
        else if (onHeader) foldDone();
        return;
    }
    if (in.pressed(KEY_L)) { switchList(-1); return; }
    if (in.pressed(KEY_R)) { switchList(1); return; }

    held_ = -1;
    if (in.holdingIn(kAddX, kAddY, kItemAddW, kAddH)) held_ = 0;
    if (in.holdingIn(kMenuX, kAddY, kMenuW, kAddH)) held_ = 1;
    if (in.pressed(KEY_SELECT) || in.tappedIn(kMenuX, kAddY, kMenuW, kAddH) || (in.pressed(KEY_Y) && onHeader)) {
        listMenu(app, id_, false, [this](App& a, ListAct act) {
            if (act == ListAct::Delete) a.pop();
            else refresh();
        });
    } else if (in.pressed(KEY_X) || in.tappedIn(kAddX, kAddY, kItemAddW, kAddH)) {
        addItems(app);
    } else if (in.pressed(KEY_B) || backTap) {
        sound::play(Sfx::Close);
        app.pop();
    }
}

void ListScene::drawTop(Gfx& g)
{
    const CheckList* l = lists::find(id_);
    if (!l) return;
    const u32 color = listColor(l->color);
    const int n = (int)l->items.size(), done = listmath::doneCount(l->items), left = n - done;

    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 28, 372, 204);

    // Left: the progress ring, with what's left in the middle.
    constexpr float cx = 92, cy = 100, r = 46;
    g.setDepth(depth::kContent);
    g.ring(cx, cy, r - 6, r + 6, fade(color, 0.16f), 48);
    g.setDepth(depth::kHero);
    drawArc(g, cx, cy, r, 12, n ? (float)done / n : 0, color);
    if (n && left == 0) {
        drawIcon(g, IconId::Check, cx, cy - 4, 40, lerp(color, kInk, 0.15f), ui(kWhite));
        g.text("all done", cx, cy + 18, 0.42f, kInkSoft, Align::Center);
    } else {
        char buf[16];
        snprintf(buf, sizeof buf, "%d", left);
        g.text(buf, cx, cy - g.lineHeight(1.3f) * 0.5f - 6, 1.3f, n ? kInk : kInkSoft, Align::Center);
        g.text(n ? "left" : "empty", cx, cy + 14, 0.42f, kInkSoft, Align::Center);
    }
    g.setDepth(depth::kContent);
    g.textFit(l->name.empty() ? "Untitled list" : l->name.c_str(), cx, 156, 140, 0.55f, kInk, Align::Center);
    g.text(progressText(*l).c_str(), cx, 178, 0.42f, kInkSoft, Align::Center);
    if (flash_ > 0)
        g.text("All done!", cx, 38, 0.5f, fade(lerp(color, kInk, 0.2f), std::min(1.0f, flash_ / 0.6f)), Align::Center);

    // Right: what's still to get.
    constexpr float rx = 168, rw = 208, kRow = 21;
    g.text(left ? "STILL TO GET" : "NOTHING LEFT", rx + 4, 34, 0.4f, kInkSoft);
    top_.follow(id_);
    const int selId = selectedItemId();
    float y = top_.begin(g, rx, 50, rw, 152) + 2;
    if (left == 0) {
        g.text(n ? "Everything is checked off" : "Add items with ", rx + rw * 0.5f, y + 40, 0.45f, kInkSoft,
               Align::Center);
        y += 60;
    }
    for (const Item& x : l->items) {
        if (x.done && x.id != sinkId_) continue;
        if (top_.visible(y, kRow)) {
            if (x.id == selId) g.roundRect(rx, y, rw - 6, kRow, 6, fade(color, 0.16f));
            if (x.done) drawCheckbox(g, rx + 6, y + 5, 11, true, color);
            else g.circle(rx + 11, y + kRow * 0.5f, 3, color);
            float tx = rx + 22;
            tx += drawQty(g, x.qty, tx, y, kRow, 0.42f, color);
            g.textFit(x.text.c_str(), tx, y + (kRow - g.lineHeight(0.48f)) * 0.5f, rx + rw - 10 - tx, 0.48f,
                      x.done ? kInkSoft : kInk);
        }
        y += kRow;
    }
    top_.end(g, y + 2);

    // Button prompts.
    float px = 26;
    const float py = 210, s = 0.4f;
    if (carryId_) {
        px += drawPrompt(g, px, py, "", "Move", kInkSoft, s) + 12;
        px += drawPrompt(g, px, py, "", "Drop", kInkSoft, s) + 12;
        drawPrompt(g, px, py, "", "Put back", kInkSoft, s);
    } else {
        px += drawPrompt(g, px, py, "", "Check", kInkSoft, s) + 10;
        px += drawPrompt(g, px, py, "", "Add", kInkSoft, s) + 10;
        px += drawPrompt(g, px, py, "", "Item", kInkSoft, s) + 10;
        if (lists::all().size() > 1) px += drawPrompt(g, px, py, "", "Lists", kInkSoft, s) + 10;
        drawPrompt(g, px, py, "SELECT", "List menu", kInkSoft, s);
    }
}

void ListScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    const CheckList* l = lists::find(id_);
    if (!l) return;
    const u32 color = listColor(l->color);
    const int n = (int)l->items.size(), done = listmath::doneCount(l->items);

    drawTile(g, *l, kBackRight + 4, 6, 26);
    char frac[24];
    snprintf(frac, sizeof frac, "%d of %d", done, n);
    const float fw = n ? g.text(frac, 314, 12, 0.45f, kInkSoft, Align::Right) : 0;
    g.textFit(l->name.empty() ? "Untitled list" : l->name.c_str(), kBackRight + 36, 9, 314 - fw - 12 - kBackRight - 36,
              0.55f, kInk);

    if (rows_.empty()) {
        if (n == 0) drawEmptyState(g, 160, kListY + kListH * 0.5f, "Nothing on this list", "Tap + Add item to start");
        else {
            const std::string hint = std::to_string(done) + (done == 1 ? " checked item" : " checked items") + " hidden";
            drawEmptyState(g, 160, kListY + kListH * 0.5f, "All done!", hint.c_str());
        }
    } else {
        // While dragging, the open rows show the order the drop would give.
        int nOpen = 0;
        for (const Row& r : rows_) nOpen += r.kind == Row::ItemRow && !l->items[r.item].done;
        std::vector<int> order(rows_.size());
        std::iota(order.begin(), order.end(), 0);
        if (dragId_ && dragFrom_ < nOpen && dragTo_ < nOpen) {
            order.erase(order.begin() + dragFrom_);
            order.insert(order.begin() + dragTo_, dragFrom_);
        }
        const int pressed = list_.pressedRow();
        list_.draw(g, [&](Gfx& g, int i, float x, float y, float w, float h, bool sel) {
            const Row& r = rows_[order[i]];
            if (r.kind == Row::DoneHeader) {
                const float my = y + h * 0.5f;
                if (sel) g.roundRect(x + 2, y + 4, w - 10, h - 8, 8, ui(hex(0xFFFFFF, 0xB0)));
                if (l->doneCollapsed) g.tri(x + 14, my - 5, x + 14, my + 5, x + 21, my, kInkSoft);
                else g.tri(x + 12, my - 3, x + 22, my - 3, x + 17, my + 4, kInkSoft);
                char label[32];
                snprintf(label, sizeof label, "DONE  \xC2\xB7  %d", done);
                const float tw = g.text(label, x + 30, my - g.lineHeight(0.42f) * 0.5f, 0.42f, kInkSoft);
                g.rect(x + 38 + tw, my, w - 56 - tw, 1, inkA(0x20));
                return;
            }
            const Item& it = l->items[r.item];
            RowLook look = sel ? Selected : (i == pressed ? Pressed : Normal);
            if (dragId_ && it.id == dragId_) look = Hole;
            if (carryId_ && it.id == carryId_) look = Lifted;
            drawItemRow(g, it, color, x, y, w, h, look);
        });
        if (dragId_) {   // the dragged row follows the stylus
            for (const Item& it : l->items)
                if (it.id == dragId_) {
                    const float y = std::clamp(dragY_ - kRowH * 0.5f, kListY - 4, kListY + kListH - kRowH + 4);
                    drawItemRow(g, it, color, 6, y, 308, kRowH, Lifted);
                }
        }
    }
    drawButton(g, kAddX, kAddY, kItemAddW, kAddH, "+  Add item", held_ == 0, color);
    drawButton(g, kMenuX, kAddY, kMenuW, kAddH, "Menu", held_ == 1, color);
}

// ============================================================= ListEditScene

namespace {
constexpr float kFX = 8, kFW = 304;
constexpr float kNameY = 6, kNameH = 36;
constexpr float kIconY = 66, kIconH = 32;
constexpr float kColY = 120, kColH = 26, kColX = 70, kColStep = 30;
constexpr float kHideY = 158, kHideH = 32;
constexpr float kEBtnY = 202, kEBtnH = 32;
float iconChipW() { return (kFW - (listmath::kIcons - 1) * 4) / listmath::kIcons; }
float iconChipX(int k) { return kFX + k * (iconChipW() + 4); }
}

ListEditScene::ListEditScene(int listId) : id_(listId) {}

void ListEditScene::update(App& app, const Input& in, float dt)
{
    top_.update(dt);
    CheckList* l = lists::find(id_);
    if (!l) { app.pop(); return; }
    const int id = id_;

    held_ = -1;
    if (in.holdingIn(kFX, kNameY, kFW, kNameH)) held_ = 0;
    if (in.holdingIn(8, kEBtnY, 96, kEBtnH)) held_ = 2;
    if (in.holdingIn(216, kEBtnY, 96, kEBtnH)) held_ = 3;
    if (in.holdingIn(kFX, kHideY, kFW, kHideH)) held_ = 4;

    if (in.tappedIn(kFX, kNameY, kFW, kNameH) || in.pressed(KEY_X)) {
        sound::play(Sfx::Open);
        app.push(std::make_unique<TextEditScene>("List name", l->name, TextEditScene::SingleLine, 40,
            [id](App&, bool saved, const std::string& text) {
                CheckList* x = lists::find(id);
                if (x && saved && !text.empty()) { x->name = text; lists::save(); }
            }));
        return;
    }
    bool changed = false;
    for (int k = 0; k < listmath::kIcons; k++)
        if (in.tappedIn(iconChipX(k), kIconY, iconChipW(), kIconH)) { l->icon = k; changed = true; }
    if (in.pressed(KEY_L)) { l->icon = (l->icon + listmath::kIcons - 1) % listmath::kIcons; changed = true; }
    if (in.pressed(KEY_R)) { l->icon = (l->icon + 1) % listmath::kIcons; changed = true; }
    for (int k = 0; k < kColors; k++)
        if (in.tappedIn(kColX + k * kColStep, kColY, kColStep - 2, kColH)) { l->color = k; changed = true; }
    if (in.tappedIn(kFX, kHideY, kFW, kHideH)) { l->hideDone = !l->hideDone; changed = true; }
    if (changed) { lists::save(); sound::play(Sfx::Toggle); }

    if (in.pressed(KEY_Y) || in.tappedIn(8, kEBtnY, 96, kEBtnH)) {
        sound::play(Sfx::Open);
        app.push(std::make_unique<DialogScene>("Delete list?",
            "\"" + l->name + "\" and its " + std::to_string(l->items.size()) +
                (l->items.size() == 1 ? " item" : " items") + " will be removed.",
            "Delete", "Cancel", [id](App& a, bool ok) {
                if (!ok) return;
                auto& v = lists::all();
                v.erase(std::remove_if(v.begin(), v.end(), [id](const CheckList& x) { return x.id == id; }), v.end());
                lists::save();
                a.pop();
            }, true));
        return;
    }
    if (in.pressed(KEY_A | KEY_B) || in.tappedIn(216, kEBtnY, 96, kEBtnH)) {
        sound::play(Sfx::Close);
        app.pop();
    }
}

void ListEditScene::drawTop(Gfx& g)
{
    const CheckList* l = lists::find(id_);
    if (l) drawListPreview(g, *l, top_);
}

void ListEditScene::drawBottom(Gfx& g)
{
    const CheckList* l = lists::find(id_);
    if (!l) return;
    const u32 accent = listColor(l->color);

    focus::add(kFX, kNameY, kFW, kNameH);
    g.roundRect(kFX, kNameY, kFW, kNameH, 10, held_ == 0 ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xE8)));
    g.text("LIST", kFX + 10, kNameY + 2, 0.38f, kInkSoft);
    g.textFit(l->name.empty() ? "Tap to name it" : l->name.c_str(), kFX + 10, kNameY + 15, kFW - 20, 0.52f,
              l->name.empty() ? fade(kInkSoft, 0.7f) : kInk);

    g.text("ICON", kFX + 2, kIconY - 14, 0.38f, kInkSoft);
    g.text("", kFX + kFW - 2, kIconY - 16, 0.45f, kInkSoft, Align::Right);
    for (int k = 0; k < listmath::kIcons; k++) {
        const float x = iconChipX(k), w = iconChipW();
        const bool on = l->icon == k;
        drawChip(g, x, kIconY, w, kIconH, "", on, false, accent);
        drawGlyph(g, k, x + w * 0.5f, kIconY + kIconH * 0.5f, 22, on ? kWhite : kInk, on ? accent : ui(hex(0xFFFFFF)));
    }

    g.text("COLOR", kFX + 2, kColY + 6, 0.4f, kInkSoft);
    for (int k = 0; k < kColors; k++) {
        const float x = kColX + k * kColStep;
        const float cx = x + (kColStep - 2) * 0.5f, cy = kColY + kColH * 0.5f;
        focus::add(x, kColY, kColStep - 2, kColH);
        if (k == l->color) g.circle(cx, cy, 12, fade(listColor(k), 0.35f));
        g.circle(cx, cy, 8, listColor(k));
    }

    focus::add(kFX, kHideY, kFW, kHideH);
    g.roundRect(kFX, kHideY, kFW, kHideH, 10, held_ == 4 ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0x90)));
    g.text("Hide checked items", kFX + 10, kHideY + (kHideH - g.lineHeight(0.48f)) * 0.5f, 0.48f, kInk);
    drawToggle(g, kFX + kFW - 50, kHideY + 5, l->hideDone, accent, false);

    drawButton(g, 8, kEBtnY, 96, kEBtnH, "Delete", held_ == 2, kDanger);
    drawButton(g, 216, kEBtnY, 96, kEBtnH, "Done", held_ == 3, accent);
}
