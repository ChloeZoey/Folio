#include "apps/PasswordsScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <memory>

#include "apps/GeneratorScene.hpp"
#include "apps/VaultStore.hpp"
#include "core/App.hpp"
#include "core/Clipboard.hpp"
#include "core/Clock.hpp"
#include "core/DebugOpen.hpp"
#include "core/Input.hpp"
#include "core/Settings.hpp"
#include "core/Sound.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "scenes/DialogScene.hpp"
#include "scenes/TextEditScene.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

using namespace theme;

namespace {
const u32 kAccentPw = hex(0x4A5F7A);
constexpr float kFindX = 40, kFindY = 6, kFindW = 186, kFindH = 26;
constexpr float kNewX = 232, kNewW = 82;
constexpr float kListX = 6, kListY = 38, kListW = 308, kListH = 164;
constexpr float kShowX = 6, kShowY = 206, kShowW = 110, kShowH = 28;   // Show / Hide the selected password
constexpr float kRevealSeconds = 30;
// A login's buttons: Show, Copy, Generate, Delete, Done.
constexpr int kLoginBtns = 5;
constexpr float kBtnRowY = 202;
constexpr struct { float x, w; } kLoginBtn[kLoginBtns] = {{6, 52}, {62, 52}, {118, 76}, {198, 60}, {262, 52}};

AppVault& pwVault() { return AppVault::get(AppVault::Passwords); }

SecureString lowerStr(const std::string& in)
{
    SecureString s = in;
    for (char& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

// The editor for a login's fields: nothing typed is learned, and it closes
// itself if Passwords locks (idle, sleep).
std::unique_ptr<TextEditScene> privateEditor(const std::string& title, const std::string& text, bool multi, size_t max,
                                             bool secret, TextEditScene::Callback done)
{
    auto ed = std::make_unique<TextEditScene>(title, text, multi ? TextEditScene::MultiLine : TextEditScene::SingleLine,
                                              max, std::move(done));
    ed->setPrivacy(secret ? TextEditScene::Secret : TextEditScene::Private);
    ed->setGuard([](const Input& in) { return pwVault().keepAlive(in.down || in.touching || in.held); });
    return ed;
}

struct FieldDef {
    const char* label;
    SecureString Login::*member;
    bool multiline;
    bool secret;      // password keyboard only
    size_t max;
};
const FieldDef kFields[] = {
    {"Title", &Login::title, false, false, 60},
    {"Username", &Login::username, false, true, 120},
    {"Password", &Login::password, false, true, 128},
    {"Website", &Login::website, false, true, 200},
    {"Notes", &Login::notes, true, false, 1000},
};
constexpr int kFieldCount = sizeof kFields / sizeof kFields[0];
constexpr int kPasswordField = 2;

std::vector<WarnSection> helpText()
{
    return {
        {"Passwords", "Saved logins: a title, username, password, website and notes. Tap one to see it; double tap "
                      "or A opens it. X or + New adds one. Find (or SELECT) filters by typing."},
        {"Seeing a password", "It shows as dots until you tap Show: in the list (or R) for the selected login, or "
                              "inside a login (or Y). It hides again after 30 seconds or when "
                              "you leave. The top screen never shows it unless you reveal it. Digits are blue, "
                              "symbols orange and capitals underlined, so look-alikes are easy to tell apart."},
        {"The generator", "Random passwords or passphrases of words, from the console's secure random numbers. Open "
                          "it from a login's password, from the menu, or from the launcher without unlocking "
                          "Passwords. Nothing it makes is saved unless you put it in a login."},
        {"Two layers", "Passwords is always encrypted with its own password (AES-256, a key made from the password "
                       "with PBKDF2). With Folio's screen lock and data encryption on, Folio's layer is added on top."},
        {"Locks itself", "Asked every time you open it, after the console sleeps or goes to the HOME Menu, and after "
                         "2 minutes without a tap or button press. Leaving wipes the decrypted logins and the key "
                         "from memory (as far as the app can: see the README)."},
        {"Kept private", "Nothing typed here is learned for word suggestions or handwriting. Find, the home screen and "
                         "Transfer never show Passwords. Backups copy it still encrypted."},
    };
}
} // namespace

void openGenerator(App& app)
{
    sound::play(Sfx::Open);
    app.push(std::make_unique<GeneratorScene>());
}

// ============================================================ PasswordsScene

PasswordsScene::PasswordsScene()
    : gate_([] {
          GateSpec s;
          s.id = AppVault::Passwords;
          s.icon = IconId::Key;
          s.accent = kAccentPw;
          s.warned = &settings().passwordsWarned;
          s.warning = passwordsWarning();
          s.emptyText = "{\"logins\":[]}";
          s.extras.push_back({"Password generator", [](App& a) { openGenerator(a); }});
          s.onOpen = [] {
              if (pwVault().demo()) logins::seedDemo();
              else logins::load();
          };
          s.onClose = [] { logins::wipe(); };   // also run the moment it locks (AppVault::setOnLock)
          return s;
      }())
{
    list_.setBounds(kListX, kListY, kListW, kListH);
    list_.setRowHeight(38);
    list_.setSelectFirst(true);
}

PasswordsScene::~PasswordsScene() { hide(); }

void PasswordsScene::hide()
{
    if (!revealId_) return;
    revealId_ = 0;
    revealLeft_ = 0;
    secmem::requestScrub();   // the shown password may still be in the frame's glyph buffers
}

void PasswordsScene::refresh()
{
    rows_.clear();
    const SecureString f = lowerStr(filter_);
    SecureString hay;
    for (const Login& l : logins::all()) {
        if (!f.empty()) {
            hay = lowerStr(l.title);
            hay += ' ';
            hay += lowerStr(l.username);
            hay += ' ';
            hay += lowerStr(l.website);
            if (hay.find(f) == std::string::npos) continue;
        }
        rows_.push_back(l.id);
    }
    list_.setCount((int)rows_.size());
}

int PasswordsScene::selectedId() const
{
    if (rows_.empty()) return -1;
    return rows_[std::min(list_.selected(), (int)rows_.size() - 1)];
}

void PasswordsScene::help(App& app)
{
    sound::play(Sfx::Open);
    app.push(std::make_unique<VaultWarningScene>("Passwords help", IconId::Key, kAccentPw, helpText(), false, nullptr));
}

void PasswordsScene::newLogin(App& app)
{
    Login l;
    l.id = logins::newId();
    l.modified = (long long)rtc::nowMs();
    logins::all().push_back(l);
    sound::play(Sfx::Open);
    app.push(std::make_unique<LoginScene>(l.id, true));
}

void PasswordsScene::menu(App& app)
{
    const int id = selectedId();
    const Login* l = logins::find(id);
    std::vector<std::string> opts;
    if (l) { opts.push_back("Open"); opts.push_back("!Delete"); }
    const int base = (int)opts.size();
    opts.push_back("Password generator");
    opts.push_back("Change the Passwords password");
    opts.push_back("Help");
    opts.push_back("Read the warning again");
    opts.push_back("Lock now");
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>(l ? (l->title.empty() ? "Untitled" : l->title) : "Passwords", opts,
        [this, id, base](App& a, int c) {
            if (c < 0) return;
            if (base && c == 0) { a.push(std::make_unique<LoginScene>(id, false)); return; }
            if (base && c == 1) {
                const Login* x = logins::find(id);
                if (!x) return;
                a.push(std::make_unique<DialogScene>("Delete this login?",
                    (x->title.empty() ? std::string("It") : "\"" + x->title + "\"") + " will be deleted for good.",
                    "Delete", "Cancel", [this, id](App&, bool ok) {
                        if (!ok) return;
                        auto& v = logins::all();
                        // Erasing moves the later logins down; what is left
                        // over is wiped as the strings are assigned or destroyed.
                        v.erase(std::remove_if(v.begin(), v.end(), [id](const Login& y) { return y.id == id; }), v.end());
                        logins::save();
                        refresh();
                    }, true));
                return;
            }
            switch (c - base) {
            case 0: openGenerator(a); break;
            case 1: gate_.changePassword(a); break;
            case 2: help(a); break;
            case 3: gate_.showWarning(a); break;
            case 4: pwVault().close(); break;   // the gate wipes and asks again
            }
        }));
}

void PasswordsScene::update(App& app, const Input& in, float dt)
{
    const bool ready = gate_.update(app, in);
    if (ready != wasReady_) {   // unlocked or locked: rebuild (or empty) the list
        wasReady_ = ready;
        filter_.wipe();
        refresh();
    }
    if (!ready) { hide(); return; }
    if (revealId_ && (revealId_ != selectedId() || (revealLeft_ -= dt) <= 0)) hide();
    if (pendingNew_) { pendingNew_ = false; newLogin(app); return; }
    static bool shownList = false;   // screenshots: a password shown in the list (debug builds only)
    if (!shownList && debugFlag("/show") && !rows_.empty()) {
        shownList = true;
        if (const Login* l = logins::find(selectedId())) { revealId_ = l->id; revealLeft_ = kRevealSeconds; }
    }
    static bool shownDetail = false;   // screenshots: a login opened (debug builds only)
    if (!shownDetail && debugFlag("/detail") && !rows_.empty()) {
        shownDetail = true;
        int id = rows_[0];
        for (const Login& l : logins::all()) if (l.title == "Library card") id = l.id;
        app.push(std::make_unique<LoginScene>(id, false));
        return;
    }

    const bool backTap = back_.update(in);
    const int picked = list_.update(in, dt);
    if (picked >= 0 && picked < (int)rows_.size()) {
        sound::play(Sfx::Open);
        app.push(std::make_unique<LoginScene>(rows_[picked], false));
        return;
    }
    held_ = in.holdingIn(kFindX, kFindY, kFindW, kFindH) ? 0 : in.holdingIn(kNewX, kFindY, kNewW, kFindH) ? 1
          : in.holdingIn(kShowX, kShowY, kShowW, kShowH) ? 2 : -1;
    // Show: the selected login's password on the top screen, without opening it.
    if (in.pressed(KEY_R) || in.tappedIn(kShowX, kShowY, kShowW, kShowH)) {
        const Login* l = logins::find(selectedId());
        if (revealId_) hide();
        else if (l && !l->password.empty()) { revealId_ = l->id; revealLeft_ = kRevealSeconds; }
        else { sound::play(Sfx::Error); return; }
        sound::play(Sfx::Toggle);
        return;
    }
    if (in.tappedIn(kFindX, kFindY, kFindW, kFindH) || in.pressed(KEY_SELECT)) {
        sound::play(Sfx::Open);
        app.push(privateEditor("Find a login", filter_, false, 40, false, [this](App&, bool saved, const std::string& t) {
            if (!saved) return;
            filter_ = t;
            list_.setSelected(0);
            refresh();
        }));
        return;
    }
    if (in.pressed(KEY_X) || in.tappedIn(kNewX, kFindY, kNewW, kFindH)) { newLogin(app); return; }
    if (list_.longPressed() >= 0 || in.pressed(KEY_Y)) { menu(app); return; }
    if (in.pressed(KEY_B) || backTap) {
        if (!filter_.empty()) { filter_.wipe(); refresh(); sound::play(Sfx::Close); return; }
        sound::play(Sfx::Close);
        app.pop();
    }
}

void PasswordsScene::drawTop(Gfx& g)
{
    if (!gate_.ready()) { gate_.drawLockedTop(g); return; }
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 28, 372, 204);
    g.setDepth(depth::kContent);
    const Login* l = logins::find(selectedId());
    if (!l) {
        g.text(filter_.empty() ? "No saved logins yet" : "No matches", 200, 90, 0.65f, kInkSoft, Align::Center);
        g.text(filter_.empty() ? "Press  or tap + New" : "Press  to clear the search", 200, 120, 0.45f,
               kInkSoft, Align::Center);
    } else {
        g.circle(52, 66, 20, kAccentPw);
        drawIcon(g, IconId::Key, 52, 66, 24, kWhite, kAccentPw);
        g.textFit(l->title.empty() ? "Untitled" : l->title.c_str(), 84, 48, 290, 0.75f, kInk);
        if (!l->website.empty()) g.textFit(l->website.c_str(), 84, 74, 290, 0.46f, kInkSoft);
        float y = 104;
        auto row = [&](const char* label, const std::string& v) {
            g.text(label, 104, y + 2, 0.42f, kInkSoft, Align::Right);
            g.textFit(v.c_str(), 114, y, 260, 0.52f, kInk);
            y += 24;
        };
        if (!l->username.empty()) row("username", l->username);
        const bool shown = revealId_ == l->id && !l->password.empty();
        if (shown) {   // look-alikes told apart, as in the login itself
            g.text("password", 104, y + 2, 0.42f, kInkSoft, Align::Right);
            const float sc = l->password.size() > 40 ? 0.42f : l->password.size() > 20 ? 0.5f : 0.6f;
            g.setDepth(depth::kHero);
            y = drawSecretText(g, l->password, 114, y - 2, 262, sc, false) + 6;   // returns its bottom
            g.setDepth(depth::kContent);
        } else {
            row("password", l->password.empty() ? std::string("(none)") : std::string("••••••••••"));
        }
        if (!l->notes.empty()) {
            SecureString n = l->notes;
            std::replace(n.begin(), n.end(), '\n', ' ');
            row("notes", n);
        }
        if (shown) {
            char buf[96];
            snprintf(buf, sizeof buf, "Hides in %d s. Blue: digits, orange: symbols, underlined: capitals.",
                     (int)(revealLeft_ + 0.99f));
            g.text(buf, 200, 186, 0.38f, kInkSoft, Align::Center);
        } else if (!l->password.empty()) {
            g.text("Show (\uE005) reveals the password for 30 s; A opens it to edit", 200, 180, 0.42f, kInkSoft,
                   Align::Center);
        } else {
            g.text("Open it (A) to edit", 200, 180, 0.42f, kInkSoft, Align::Center);
        }
    }
    g.text("For low-stakes accounts. Keep another copy of anything important.", 200, 210, 0.4f, kInkSoft,
           Align::Center);
}

void PasswordsScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    if (!gate_.ready()) { gate_.drawLockedBottom(g); return; }
    const SecureString find = filter_.empty() ? std::string("Find...") : "\"" + filter_ + "\"";
    const u32 findBg = held_ == 0 ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xE8));
    g.roundRect(kFindX, kFindY, kFindW, kFindH, 13, findBg);
    drawIcon(g, IconId::Find, kFindX + 16, kFindY + 13, 16, kInkSoft, withAlpha(findBg, 0xFF));
    g.textFit(find.c_str(), kFindX + 30, kFindY + 5, kFindW - 40, 0.5f, filter_.empty() ? kInkSoft : kInk);
    drawChip(g, kNewX, kFindY, kNewW, kFindH, "+ New", true, held_ == 1, kAccentPw);
    if (rows_.empty()) {
        drawEmptyState(g, 160, kListY + kListH * 0.5f, filter_.empty() ? "No logins" : "No matches",
                       filter_.empty() ? "Tap + New to save one" : nullptr);
    } else {
        const int pressed = list_.pressedRow();
        list_.draw(g, [&](Gfx& g, int i, float x, float y, float w, float h, bool sel) {
            const Login* l = logins::find(rows_[i]);
            if (!l) return;
            g.roundRect(x + 2, y + 2, w - 10, h - 4, 10,
                        sel ? ui(hex(0xFFFFFF, 0xF0)) : (i == pressed ? ui(hex(0xFFFFFF, 0xC0)) : ui(hex(0xFFFFFF, 0x80))));
            drawIcon(g, IconId::Key, x + 20, y + h * 0.5f, 18, kInkSoft, ui(hex(0xFFFFFF)));
            const SecureString& sub = !l->username.empty() ? l->username : l->website;
            g.textFit(l->title.empty() ? "Untitled" : l->title.c_str(), x + 38, sub.empty() ? y + 10 : y + 3, w - 56,
                      0.52f, kInk);
            if (!sub.empty()) g.textFit(sub.c_str(), x + 38, y + 20, w - 56, 0.4f, kInkSoft);
        });
    }
    if (!rows_.empty()) {
        const Login* sel = logins::find(selectedId());
        const bool can = sel && !sel->password.empty();
        drawChip(g, kShowX, kShowY, kShowW, kShowH, revealId_ ? " Hide" : " Show", can, held_ == 2, kAccentPw);
    }
    g.text(" Menu: generator, help", 216, 214, 0.38f, kInkSoft, Align::Center);
}

// ================================================================ LoginScene

LoginScene::LoginScene(int id, bool isNew) : id_(id), isNew_(isNew)
{
    fields_.setBounds(6, 6, 308, 190);
    fields_.setRowHeight(38);
    fields_.setCount(kFieldCount);
    if (debugFlag("/reveal")) { reveal_ = true; revealLeft_ = kRevealSeconds; }
}

LoginScene::~LoginScene()
{
    reveal_ = false;
    secmem::requestScrub();   // a revealed password may still be in the frame's glyph buffers
}

void LoginScene::close(App& app)
{
    // A brand-new login left empty is dropped.
    Login* l = logins::find(id_);
    if (l && l->title.empty() && l->username.empty() && l->password.empty() && l->website.empty() && l->notes.empty()) {
        auto& v = logins::all();
        const int id = id_;
        v.erase(std::remove_if(v.begin(), v.end(), [id](const Login& x) { return x.id == id; }), v.end());
    } else if (l) {
        logins::sort();
    }
    logins::save();
    sound::play(Sfx::Close);
    app.pop();
}

void LoginScene::editField(App& app, int f)
{
    Login* l = logins::find(id_);
    if (!l) return;
    const int id = id_;
    auto member = kFields[f].member;
    if (f == kPasswordField) {
        sound::play(Sfx::Open);
        app.push(std::make_unique<ActionSheetScene>("Password", std::vector<std::string>{"Type it", "Generate one"},
            [id, member](App& a, int c) {
                if (c == 0) {
                    Login* x = logins::find(id);
                    if (!x) return;
                    a.push(privateEditor("Password (shown while you type)", x->password, false, 128, true,
                        [id](App&, bool saved, const std::string& t) {
                            Login* y = logins::find(id);
                            if (!y || !saved) return;
                            y->password = t;   // the old one is wiped first (SecureString)
                            y->modified = (long long)rtc::nowMs();
                            logins::save();
                        }));
                } else if (c == 1) {
                    a.push(std::make_unique<GeneratorScene>([id](App&, const std::string& pw) {
                        Login* y = logins::find(id);
                        if (!y || !pwVault().isOpen()) return;
                        y->password = pw;
                        y->modified = (long long)rtc::nowMs();
                        logins::save();
                    }));
                }
                (void)member;
            }));
        return;
    }
    sound::play(Sfx::Open);
    app.push(privateEditor(kFields[f].label, (*l).*member, kFields[f].multiline, kFields[f].max, kFields[f].secret,
        [id, member](App&, bool saved, const std::string& t) {
            Login* y = logins::find(id);
            if (!y || !saved) return;
            (*y).*member = t;
            y->modified = (long long)rtc::nowMs();
            logins::save();
        }));
}

void LoginScene::update(App& app, const Input& in, float dt)
{
    // Locked meanwhile (idle, sleep): nothing to show here.
    if (!pwVault().keepAlive(in.down || in.touching || in.held) || !logins::find(id_)) {
        reveal_ = false;
        app.pop();
        return;
    }
    if (reveal_ && (revealLeft_ -= dt) <= 0) reveal_ = false;
    const int picked = fields_.update(in, dt);
    if (picked >= 0) { editField(app, picked); return; }
    held_ = -1;
    for (int b = 0; b < kLoginBtns; b++)
        if (in.holdingIn(kLoginBtn[b].x, kBtnRowY, kLoginBtn[b].w, 32)) held_ = b;
    auto tapped = [&](int b) { return in.tappedIn(kLoginBtn[b].x, kBtnRowY, kLoginBtn[b].w, 32); };
    if (in.pressed(KEY_Y) || tapped(0)) {
        reveal_ = !reveal_;
        revealLeft_ = kRevealSeconds;
        sound::play(Sfx::Toggle);
        return;
    }
    if (in.pressed(KEY_X) || tapped(1)) {   // Copy
        const Login* l = logins::find(id_);
        if (!l || l->password.empty()) { sound::play(Sfx::Error); return; }
        clipboard::set(l->password, true);
        sound::play(Sfx::Success);
        app.toast("Password copied. It's cleared in 60 seconds.");
        return;
    }
    if (tapped(2)) { editField(app, kPasswordField); return; }
    if (tapped(3)) {
        const int id = id_;
        const Login* l = logins::find(id_);
        sound::play(Sfx::Open);
        app.push(std::make_unique<DialogScene>("Delete this login?",
            (l && !l->title.empty() ? "\"" + l->title + "\"" : std::string("It")) + " will be deleted for good.",
            "Delete", "Cancel", [id](App& a, bool ok) {
                if (!ok) return;
                auto& v = logins::all();
                v.erase(std::remove_if(v.begin(), v.end(), [id](const Login& y) { return y.id == id; }), v.end());
                logins::save();
                a.pop();
            }, true));
        return;
    }
    if (in.pressed(KEY_B) || tapped(4)) close(app);
}

void LoginScene::drawTop(Gfx& g)
{
    const Login* l = logins::find(id_);
    if (!l) return;
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 28, 372, 204);
    g.setDepth(depth::kContent);
    g.textFit(l->title.empty() ? "Untitled" : l->title.c_str(), 200, 36, 350, 0.7f, kInk, Align::Center);
    if (!l->username.empty()) g.textFit(l->username.c_str(), 200, 64, 350, 0.5f, kInkSoft, Align::Center);
    if (l->password.empty()) {
        g.text("No password saved", 200, 110, 0.55f, kInkSoft, Align::Center);
    } else if (reveal_) {
        // Big and readable, look-alikes told apart.
        const float scale = l->password.size() > 40 ? 0.6f : l->password.size() > 20 ? 0.75f : 0.95f;
        g.setDepth(depth::kHero);
        drawSecretText(g, l->password, 26, 92, 348, scale, true);
        g.setDepth(depth::kContent);
        char buf[96];
        snprintf(buf, sizeof buf, "Hides in %d s. Blue: digits, orange: symbols, underlined: capitals.",
                 (int)(revealLeft_ + 0.99f));
        g.text(buf, 200, 192, 0.4f, kInkSoft, Align::Center);
    } else {
        const int dots = 12;
        for (int i = 0; i < dots; i++) g.circle(200 + (i - (dots - 1) * 0.5f) * 20, 118, 6, kAccentPw);
        g.text("Hidden. Show () reveals it for 30 seconds.", 200, 150, 0.44f, kInkSoft, Align::Center);
        g.text("Copy () puts it on the clipboard for 60 seconds.", 200, 168, 0.44f, kInkSoft, Align::Center);
    }
    g.text("Make sure nobody can see the screens before you reveal it.", 200, 212, 0.38f, kInkSoft, Align::Center);
}

void LoginScene::drawBottom(Gfx& g)
{
    const Login* l = logins::find(id_);
    if (!l) return;
    const int pressed = fields_.pressedRow();
    fields_.draw(g, [&](Gfx& g, int i, float x, float y, float w, float h, bool sel) {
        g.roundRect(x + 2, y + 2, w - 10, h - 4, 9,
                    sel ? ui(hex(0xFFFFFF, 0xF0)) : (i == pressed ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0x90))));
        g.text(kFields[i].label, x + 12, y + 3, 0.38f, kInkSoft);
        SecureString v = (*l).*kFields[i].member;
        if (i == kPasswordField && !v.empty() && !reveal_) v = "••••••••";
        std::replace(v.begin(), v.end(), '\n', ' ');
        g.textFit(v.empty() ? "Add" : v.c_str(), x + 12, y + 17, w - 32, 0.5f, v.empty() ? fade(kInkSoft, 0.6f) : kInk);
    });
    static const char* const kLabels[kLoginBtns] = {"Show", "Copy", "Generate", "Delete", "Done"};
    for (int b = 0; b < kLoginBtns; b++) {
        const char* label = b == 0 && reveal_ ? "Hide" : kLabels[b];
        const u32 accent = b == 3 ? kDanger : (b == 1 && l->password.empty()) ? fade(kAccentPw, 0.4f) : kAccentPw;
        drawButton(g, kLoginBtn[b].x, kBtnRowY, kLoginBtn[b].w, 32, label, held_ == b, accent);
    }
}
