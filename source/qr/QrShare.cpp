#include "qr/QrShare.hpp"

#include <3ds.h>
#include <citro2d.h>
#include <cstdio>
#include <cstring>
#include <memory>

#include "apps/DataStores.hpp"
#include "apps/ListStore.hpp"
#include "core/App.hpp"
#include "core/Date.hpp"
#include "core/DebugOpen.hpp"
#include "core/Input.hpp"
#include "core/Scene.hpp"
#include "core/Settings.hpp"
#include "core/Sound.hpp"
#include "qr/QrFormats.hpp"
#include "qr/QrImage.hpp"
#include "scenes/DialogScene.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace qrshare {

void ShareItem::wipe()
{
    qrimg::wipe(text);
    for (auto& s : shorter) qrimg::wipe(s.second);
    shorter.clear();
}

namespace { constexpr int kTex = 128; }   // texels a side: one per module, quiet zone included (117 at most)

struct CodeImage::Tex {
    C3D_Tex tex;
    Tex3DS_SubTexture sub;
    C2D_Image image;
    bool ok = false;
};

CodeImage::CodeImage() : t_(new Tex) {}

CodeImage::~CodeImage()
{
    clear();
    if (t_->ok) C3D_TexDelete(&t_->tex);
    delete t_;
}

void CodeImage::clear()
{
    if (t_->ok) {
        qrimg::wipeBytes(t_->tex.data, kTex * kTex * 2);
        GSPGPU_FlushDataCache(t_->tex.data, kTex * kTex * 2);
    }
    modules_ = version_ = 0;
}

bool CodeImage::set(const std::string& text, int maxVersion)
{
    clear();
    qrfmt::Fit fit;
    if (!qrfmt::encodeForScreen(text, fit, maxVersion)) return false;
    if (!t_->ok) {
        if (!C3D_TexInit(&t_->tex, kTex, kTex, GPU_RGB565)) { fit.wipe(); return false; }
        t_->ok = true;
        C3D_TexSetFilter(&t_->tex, GPU_NEAREST, GPU_NEAREST);
    }
    // One texel a module, white quiet zone; tiled (8x8 Morton). The first
    // rows in memory are the texture's top (v = 1), where the code starts.
    uint16_t* d = (uint16_t*)t_->tex.data;
    const int n = fit.size + 8;
    for (int y = 0; y < kTex; y++)
        for (int x = 0; x < kTex; x++) {
            const int mx = x - 4, my = y - 4;
            const bool dark = mx >= 0 && my >= 0 && mx < fit.size && my < fit.size && fit.dark(mx, my);
            const int ty = y;
            const u32 i = (u32)(((ty >> 3) * (kTex / 8) + (x >> 3)) * 64 + ((x & 1) | ((ty & 1) << 1) | ((x & 2) << 1) |
                                                                             ((ty & 2) << 2) | ((x & 4) << 2) | ((ty & 4) << 3)));
            d[i] = dark ? 0x0000 : 0xFFFF;
        }
    GSPGPU_FlushDataCache(d, kTex * kTex * 2);
    t_->sub = {(u16)n, (u16)n, 0.0f, 1.0f, n / (float)kTex, 1.0f - n / (float)kTex};
    t_->image = {&t_->tex, &t_->sub};
    modules_ = n;
    version_ = fit.version;
    lowEcc_ = fit.lowEcc;
    fit.wipe();
    return true;
}

void CodeImage::draw(Gfx& g, float x, float y, int px) const
{
    if (!ready()) return;
    g.image(t_->image, x, y, (float)px, (float)px);
}

namespace {               // texels a side: one per module, quiet zone included (117 at most)
constexpr float kSecretSeconds = 60;    // a 2FA secret hides itself after this
constexpr int kNormalCap = 6;           // pixels a module unless "Bigger"
const u32 kAccent = hex(0x0F7896);

class QrShowScene : public Scene {
public:
    QrShowScene(ShareItem item) : item_(std::move(item))
    {
        hidden_ = item_.secret && !debugFlag("/shown");   // debug: screenshots of the shown code
        code_.set(item_.text);
        qrimg::wipe(item_.text);   // the modules are all we need now
        for (auto& s : item_.shorter) qrimg::wipe(s.second);
        if (code_.ready()) maxPx_ = qrfmt::modulePixels(code_.modules() - 8, 240, 99);
    }

    ~QrShowScene() override { item_.wipe(); }

    bool showsCodeToScan() const override { return true; }
    bool showsStatusBar() const override { return false; }
    const char* title() const override { return "QR code"; }

    void update(App& app, const Input& in, float dt) override
    {
        if (item_.guard && !item_.guard(in)) { app.pop(); return; }
        if (!hidden_ && item_.secret) {
            shownFor_ += dt;
            if (shownFor_ >= kSecretSeconds) { hidden_ = true; sound::play(Sfx::Toggle); }
        }
        const bool backTap = back_.update(in);
        if (item_.secret && (in.pressed(KEY_A) || in.tappedIn(kBtnX, kBtnY, kBtnW, kBtnH))) {
            hidden_ = !hidden_;
            shownFor_ = 0;
            sound::play(Sfx::Toggle);
            return;
        }
        if (!item_.secret && canGrow() && (in.pressed(KEY_A) || in.pressed(KEY_X) || in.tappedIn(kBtnX, kBtnY, kBtnW, kBtnH))) {
            bigger_ = !bigger_;
            sound::play(Sfx::Toggle);
            return;
        }
        if (in.pressed(KEY_B) || backTap) {
            sound::play(Sfx::Close);
            app.pop();
        }
    }

    void drawTop(Gfx& g) override
    {
        g.setDepth(0);
        g.rect(0, 0, 400, 240, hex(0xFFFFFF));   // white in the dark theme too
        if (hidden_ || !code_.ready()) {
            g.text(item_.secret ? "Hidden. Tap Show on the touch screen." : "Couldn't draw the code", 200, 110, 0.5f,
                   hex(0x5A6470), Align::Center);
            return;
        }
        const int px = pixels();
        const int side = code_.modules() * px;
        code_.draw(g, (float)((400 - side) / 2), (float)((240 - side) / 2), px);
        if (item_.secret) {
            char left[32];
            snprintf(left, sizeof left, "Hides in %d s", (int)(kSecretSeconds - shownFor_ + 0.99f));
            g.text(left, 396, 222, 0.4f, hex(0x5A6470), Align::Right);
        }
    }

    void drawBottom(Gfx& g) override
    {
        back_.draw(g);
        g.textFit(item_.kind.c_str(), kBackRight + 4, 8, 270, 0.5f, kAccent);
        drawPanel(g, 8, 40, 304, 136);
        g.textFit(item_.title.c_str(), 20, 50, 280, 0.6f, kInk);
        char info[64];
        snprintf(info, sizeof info, "Version %d, error correction %s", code_.version(), code_.lowEcc() ? "L" : "M");
        g.text(info, 20, 80, 0.4f, kInkSoft);
        g.textWrapped("Turn up the brightness; scan from 15\u201330 cm. (Folio turns it up while the code shows.)", 20,
                      100, 0.44f, kInk, 284);
        if (item_.secret)
            g.textWrapped("Anyone who sees this code can make your sign-in codes.", 20, 146, 0.42f, kDanger, 284);
        if (item_.secret) {
            drawButton(g, kBtnX, kBtnY, kBtnW, kBtnH, hidden_ ? "Show" : "Hide", false, kAccent);
        } else if (canGrow()) {
            drawButton(g, kBtnX, kBtnY, kBtnW, kBtnH, bigger_ ? "Smaller" : "Bigger", false, kAccent);
        }
        drawHints(g, "\uE001 Back");
    }

private:
    static constexpr float kBtnX = 196, kBtnY = 182, kBtnW = 112, kBtnH = 34;
    bool canGrow() const { return maxPx_ > kNormalCap; }
    int pixels() const { return bigger_ ? maxPx_ : (maxPx_ < kNormalCap ? maxPx_ : kNormalCap); }

    ShareItem item_;
    CodeImage code_;
    int maxPx_ = 2;
    bool bigger_ = false;
    bool hidden_ = false;
    float shownFor_ = 0;
    BackButton back_;
};

void tooLong(App& app, size_t bytes)
{
    char msg[300];
    snprintf(msg, sizeof msg,
             "A code that reads off this screen holds about 850 letters (fewer with accents or symbols); this is "
             "%zu bytes. Shorten it, or share it another way (Transfer).", bytes);
    sound::play(Sfx::Error);
    app.push(std::make_unique<DialogScene>("Too long for a QR code", msg, "OK", nullptr, nullptr, false));
}

int zoneOffset()
{
    const Settings& s = settings();
    return s.homeUtcOffset + (s.homeDst ? 60 : 0);
}

qr::Card toCard(const Contact& c)
{
    qr::Card k;
    k.first = c.first;
    k.last = c.last;
    k.company = c.company;
    k.mobile = c.mobile;
    k.home = c.home;
    k.work = c.work;
    k.email = c.email;
    k.address = c.address;
    k.birthday = c.birthday;
    k.notes = c.notes;
    return k;
}
} // namespace

void show(App& app, ShareItem item)
{
    qrfmt::Fit fit;
    if (qrfmt::encodeForScreen(item.text, fit)) {
        fit.wipe();
        sound::play(Sfx::Open);
        app.push(std::make_unique<QrShowScene>(std::move(item)));
        return;
    }
    // Too dense: offer the first shorter form that fits.
    for (auto& s : item.shorter) {
        if (!qrfmt::encodeForScreen(s.second, fit)) continue;
        fit.wipe();
        const std::string what = s.first;
        ShareItem shorter = item;
        shorter.text = s.second;
        shorter.shorter.clear();
        item.wipe();
        sound::play(Sfx::Error);
        app.push(std::make_unique<DialogScene>("Too much for one QR code",
            "It fits if you leave out " + what + ". The code would be the rest.", "Leave out", "Cancel",
            [shorter](App& a, bool ok) mutable {
                if (ok) show(a, shorter);
                shorter.wipe();
            }));
        return;
    }
    const size_t bytes = item.text.size();
    item.wipe();
    tooLong(app, bytes);
}

ShareItem fromContact(const Contact& c)
{
    ShareItem it;
    it.kind = "Contact (vCard)";
    it.title = c.displayName();
    qr::Card k = toCard(c);
    it.text = qrfmt::vcard(k);
    k.notes.clear();
    it.shorter.push_back({"the notes", qrfmt::vcard(k)});
    k.address.clear();
    it.shorter.push_back({"the notes and the address", qrfmt::vcard(k)});
    return it;
}

ShareItem fromEvent(const Event& e)
{
    ShareItem it;
    it.kind = "Event (calendar)";
    it.title = e.title.empty() ? "Event" : e.title;
    qr::EventInfo k;
    k.title = e.title;
    k.notes = e.notes;
    k.date = e.date;
    k.allDay = e.allDay;
    k.start = e.start;
    k.end = e.end;
    k.repeat = e.repeat;
    const bool zone = settings().homeZoneSet;
    it.text = qrfmt::vevent(k, zone, zoneOffset());
    k.notes.clear();
    it.shorter.push_back({"the notes", qrfmt::vevent(k, zone, zoneOffset())});
    return it;
}

ShareItem fromNote(const Note& n)
{
    ShareItem it;
    it.kind = "Note (text)";
    it.title = n.title();
    it.text = qrfmt::noteText(n.body);
    return it;
}

ShareItem fromTask(const Task& t)
{
    ShareItem it;
    it.kind = "To-do (text)";
    it.title = t.title;
    std::string s = std::string(t.done ? "\xE2\x98\x91 " : "\xE2\x98\x90 ") + t.title;
    if (t.due) s += "\nDue " + date::formatLong(t.due);
    const std::string base = s;
    if (!t.notes.empty()) s += "\n" + t.notes;
    it.text = s;
    if (!t.notes.empty()) it.shorter.push_back({"the notes", base});
    return it;
}

ShareItem fromList(const CheckList& l)
{
    ShareItem it;
    it.kind = "List (text)";
    it.title = l.name.empty() ? "List" : l.name;
    std::vector<std::pair<std::string, bool>> items, open;
    for (const auto& i : l.items) {
        std::string t = i.text;
        if (i.qty > 1) t += " \xC3\x97" + std::to_string(i.qty);
        items.push_back({t, i.done});
        if (!i.done) open.push_back({t, false});
    }
    it.text = qrfmt::listText(l.name, items);
    if (open.size() < items.size()) it.shorter.push_back({"the checked items", qrfmt::listText(l.name, open)});
    return it;
}

} // namespace qrshare
