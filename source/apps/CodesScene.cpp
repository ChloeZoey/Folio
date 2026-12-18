#include "apps/CodesScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

#include "apps/VaultStore.hpp"
#include "apps/ZonePickerScene.hpp"
#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/DebugOpen.hpp"
#include "core/Input.hpp"
#include "core/Settings.hpp"
#include "core/Sound.hpp"
#include "qr/CodesQr.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "scenes/DialogScene.hpp"
#include "scenes/TextEditScene.hpp"
#include "ui/Focus.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

using namespace theme;

namespace {
const u32 kAccentCodes = hex(0x8A7612);
constexpr float kAddX = 232, kAddY = 6, kAddW = 82, kAddH = 26;
constexpr float kListX = 6, kListY = 38, kListW = 308, kListH = 178;
constexpr int kNextShownAt = 5;   // seconds left when the next code shows too

AppVault& codesVault() { return AppVault::get(AppVault::Codes); }

std::unique_ptr<TextEditScene> privateEditor(const std::string& title, const std::string& text, size_t max, bool secret,
                                             TextEditScene::Callback done)
{
    auto ed = std::make_unique<TextEditScene>(title, text, TextEditScene::SingleLine, max, std::move(done));
    ed->setPrivacy(secret ? TextEditScene::Secret : TextEditScene::Private);
    ed->setGuard([](const Input& in) { return codesVault().keepAlive(in.down || in.touching || in.held); });
    return ed;
}

SecureString label(const otp::Account& a)
{
    if (!a.issuer.empty()) return a.issuer;
    return a.name.empty() ? SecureString("Account") : a.name;
}

std::string zoneText()
{
    const Settings& s = settings();
    if (!s.homeZoneSet) return "Time zone not set (assuming the 3DS clock is UTC)";
    const int off = s.homeUtcOffset + (s.homeDst ? 60 : 0);
    char buf[64];
    snprintf(buf, sizeof buf, "3DS clock in UTC%c%d:%02d%s", off < 0 ? '-' : '+', abs(off) / 60, abs(off) % 60,
             s.homeDst ? " (daylight saving)" : "");
    return buf;
}

std::string correctionText()
{
    const int c = settings().otpCorrection;
    if (c == 0) return "";
    char buf[48];
    snprintf(buf, sizeof buf, "Clock correction %+d s", c);
    return buf;
}

void addAccount(App& app, otp::Account a)
{
    OtpEntry e;
    e.id = codes::newId();
    e.account = std::move(a);
    codes::all().push_back(e);
    codes::save();
    sound::play(Sfx::Success);
    app.toast(("Added " + label(e.account)).c_str());
}

bool keepOpen(const Input& in) { return codesVault().keepAlive(in.down || in.touching || in.held); }

void addScanned(App& app, otp::Account& acc)
{
    if (codesVault().isOpen()) addAccount(app, acc);
    vault::wipe(acc.secret);
}

void problem(App& app, const std::string& what)
{
    sound::play(Sfx::Error);
    app.push(std::make_unique<DialogScene>("That didn't work", what, "OK", nullptr, nullptr, false));
}

std::vector<WarnSection> helpText()
{
    return {
        {"2FA Codes", "The sign-in codes an authenticator app makes, for accounts with two-factor authentication. "
                      "Add one with + Add (or X): scan the website's QR code with the outer camera, type the secret key it shows (letters A-Z and "
                      "2-7; spaces and lowercase are fine) or type its otpauth:// link. Google Authenticator exports "
                      "scan too. Export to phone (QR), in an account's menu, shows it for a phone's authenticator."},
        {"The clock", "Codes come from the 3DS clock. The UTC time on the top screen must match a phone's to the "
                      "second or so; codes change every 30 seconds and are wrong if the clock is off by more than "
                      "about 30 s. Set your time zone in Settings (it must be the zone the 3DS clock is set to, "
                      "daylight saving included) and use Clock correction (in the menu) for drift."},
        {"Reading codes", "Each row shows the current code and a ring for the time left. In the last 5 seconds the "
                          "next code shows too. Counter-based (HOTP) accounts show a code when you tap them."},
        {"Recovery codes", "Never rely on the 3DS as your only second factor. Keep each account's recovery codes "
                           "somewhere safe, away from the 3DS."},
        {"Two layers", "2FA Codes is always encrypted with its own password (AES-256, a key made with PBKDF2). With "
                       "Folio's screen lock and data encryption on, Folio's layer is added on top."},
        {"Locks itself", "Asked every time you open it, after the console sleeps or goes to the HOME Menu, and "
                         "after 2 minutes without a tap or button press. The codes and secrets are wiped from memory "
                         "when it locks or you leave."},
    };
}
} // namespace

int64_t codesUtcMs()
{
    const Settings& s = settings();
    const int zone = s.homeZoneSet ? s.homeUtcOffset + (s.homeDst ? 60 : 0) : 0;
    return vaulttime::utcMs(rtc::nowMs(), zone, s.otpCorrection);
}

// ================================================================ CodesScene

CodesScene::CodesScene()
    : gate_([] {
          GateSpec s;
          s.id = AppVault::Codes;
          s.icon = IconId::Shield;
          s.accent = kAccentCodes;
          s.warned = &settings().codesWarned;
          s.warning = codesWarning();
          s.emptyText = "{\"codes\":[]}";
          s.onOpen = [] {
              if (codesVault().demo()) codes::seedDemo();
              else codes::load();
          };
          s.onClose = [] { codes::wipe(); };   // also run the moment it locks (AppVault::setOnLock)
          return s;
      }())
{
    list_.setBounds(kListX, kListY, kListW, kListH);
    list_.setRowHeight(50);
    list_.setSelectFirst(true);
}

CodesScene::~CodesScene()
{
    wipeCodes();
    vault::wipe(pendingScan_);
}

void CodesScene::wipeCodes()
{
    for (Shown& s : shown_) { vault::wipe(s.now); vault::wipe(s.next); }
    shown_.clear();
}

int CodesScene::selectedId() const
{
    const auto& all = codes::all();
    if (all.empty()) return -1;
    return all[std::min(list_.selected(), (int)all.size() - 1)].id;
}

// Codes are worked out once per period (or when an account changes), not
// every frame: only the counter is checked each frame.
void CodesScene::refreshCodes(bool force)
{
    utcMs_ = codesUtcMs();
    const int64_t t = utcMs_ / 1000;
    const auto& all = codes::all();
    if (force || shown_.size() != all.size()) {
        wipeCodes();
        shown_.resize(all.size());
        list_.setCount((int)all.size());
    }
    for (size_t i = 0; i < all.size(); i++) {
        const otp::Account& a = all[i].account;
        Shown& s = shown_[i];
        const uint64_t counter = a.counterBased ? a.counter : otp::totpCounter(t, a.period);
        if (s.id == all[i].id && s.counter == counter) continue;
        s.id = all[i].id;
        s.counter = counter;
        vault::wipe(s.now);
        vault::wipe(s.next);
        if (a.counterBased) continue;   // shown on request
        uint32_t now = 0, next = 0;
        if (vault::code(a, t, now, &next)) {
            s.now = otp::groupCode(otp::formatCode(now, a.digits));
            s.next = otp::groupCode(otp::formatCode(next, a.digits));
        } else {
            s.now = "error";
        }
    }
}

void CodesScene::help(App& app)
{
    sound::play(Sfx::Open);
    app.push(std::make_unique<VaultWarningScene>("2FA Codes help", IconId::Shield, kAccentCodes, helpText(), false,
                                                 nullptr));
}

void CodesScene::add(App& app)
{
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>("Add a 2FA account",
        std::vector<std::string>{"Scan QR code", "Type the secret key", "Type an otpauth:// link"}, [](App& a, int c) {
            if (c == 0) {
                codesqr::scan(a, kAccentCodes, keepOpen, addScanned);
            } else if (c == 1) {
                a.push(privateEditor("Secret key (letters A-Z and digits 2-7)", "", 128, true,
                    [](App& b, bool saved, const std::string& key) {
                        if (!saved) return;
                        std::string why;
                        otp::Account acc;
                        acc.secret = otp::normalizeSecret(key, &why);
                        if (acc.secret.empty()) { problem(b, why + "."); return; }
                        b.push(privateEditor("Website or company (e.g. Example Mail)", "", 60, false,
                            [acc](App& c2, bool ok2, const std::string& issuer) mutable {
                                if (!ok2) { vault::wipe(acc.secret); return; }
                                acc.issuer = issuer;
                                c2.push(privateEditor("Account name (optional, e.g. your email)", "", 80, false,
                                    [acc](App& d, bool ok3, const std::string& name) mutable {
                                        if (ok3) acc.name = name;
                                        if (!codesVault().isOpen()) return;
                                        addAccount(d, acc);
                                        vault::wipe(acc.secret);
                                    }));
                            }));
                    }));
            } else if (c == 2) {
                a.push(privateEditor("otpauth:// link", "otpauth://totp/", 600, true,
                    [](App& b, bool saved, const std::string& uri) {
                        if (!saved) return;
                        otp::Account acc;
                        std::string why;
                        if (!otp::parseUri(uri, acc, why)) { problem(b, why + "."); return; }
                        if (!codesVault().isOpen()) return;
                        addAccount(b, acc);
                        vault::wipe(acc.secret);
                    }));
            }
        }));
}

void CodesScene::accountMenu(App& app, int id)
{
    OtpEntry* e = codes::find(id);
    if (!e) return;
    const otp::Account& a = e->account;
    std::vector<std::string> opts = {"Rename (website)", "Rename (account)", "Digits: " + std::to_string(a.digits),
                                     std::string("Algorithm: ") + otp::algoName(a.algo),
                                     a.counterBased ? "Counter: " + std::to_string((unsigned long long)a.counter)
                                                    : "Period: " + std::to_string(a.period) + " s",
                                     "Move up", "Export to phone (QR)", "!Delete"};
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>(label(a), opts, [this, id](App& b, int c) {
        OtpEntry* x = codes::find(id);
        if (!x || c < 0) return;
        otp::Account& acc = x->account;
        switch (c) {
        case 0:
        case 1:
            b.push(privateEditor(c == 0 ? "Website or company" : "Account name", c == 0 ? acc.issuer : acc.name, 80,
                false, [id, c](App&, bool saved, const std::string& t) {
                    OtpEntry* y = codes::find(id);
                    if (!y || !saved) return;
                    (c == 0 ? y->account.issuer : y->account.name) = t;
                    codes::save();
                }));
            break;
        case 2:
            b.push(std::make_unique<ActionSheetScene>("Digits", std::vector<std::string>{"6", "7", "8"},
                acc.digits - 6, [this, id](App&, int p) {
                    OtpEntry* y = codes::find(id);
                    if (!y || p < 0) return;
                    y->account.digits = 6 + p;
                    codes::save();
                    refreshCodes(true);
                }));
            break;
        case 3:
            b.push(std::make_unique<ActionSheetScene>("Algorithm (most sites: SHA1)",
                std::vector<std::string>{"SHA1", "SHA256", "SHA512"}, (int)acc.algo, [this, id](App&, int p) {
                    OtpEntry* y = codes::find(id);
                    if (!y || p < 0) return;
                    y->account.algo = (otp::Algo)p;
                    codes::save();
                    refreshCodes(true);
                }));
            break;
        case 4:
            if (acc.counterBased) {
                b.toast("The counter goes up each time you get a code");
            } else {
                const int periods[] = {30, 60, 15};
                int cur = acc.period == 60 ? 1 : acc.period == 15 ? 2 : 0;
                b.push(std::make_unique<ActionSheetScene>("Period (most sites: 30 s)",
                    std::vector<std::string>{"30 seconds", "60 seconds", "15 seconds"}, cur, [this, id, periods](App&, int p) {
                        OtpEntry* y = codes::find(id);
                        if (!y || p < 0) return;
                        y->account.period = periods[p];
                        codes::save();
                        refreshCodes(true);
                    }));
            }
            break;
        case 5: {
            auto& v = codes::all();
            for (size_t i = 1; i < v.size(); i++)
                if (v[i].id == id) { std::swap(v[i], v[i - 1]); list_.setSelected((int)i - 1); break; }
            codes::save();
            refreshCodes(true);
            break;
        }
        case 6: codesqr::exportAccount(b, acc, keepOpen); break;
        case 7:
            b.push(std::make_unique<DialogScene>("Delete " + label(acc) + "?",
                "Its secret is deleted for good. Make sure you can still sign in (another authenticator or recovery "
                "codes) or have turned 2FA off for it first.", "Delete", "Cancel", [this, id](App&, bool ok) {
                    if (!ok) return;
                    auto& v = codes::all();
                    for (OtpEntry& y : v) if (y.id == id) vault::wipe(y.account.secret);
                    v.erase(std::remove_if(v.begin(), v.end(), [id](const OtpEntry& y) { return y.id == id; }), v.end());
                    codes::save();
                    refreshCodes(true);
                }, true));
            break;
        }
    }));
}

void CodesScene::appMenu(App& app)
{
    std::vector<std::string> opts = {"Add an account", "Clock correction", "Time zone", "Change the 2FA Codes password",
                                     "Help", "Read the warning again", "Lock now"};
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>("2FA Codes", opts, [this](App& a, int c) {
        switch (c) {
        case 0: add(a); break;
        case 1: a.push(std::make_unique<ClockCorrectionScene>()); break;
        case 2: a.push(std::make_unique<ZonePickerScene>(ZonePickerScene::HomeZone)); break;
        case 3: gate_.changePassword(a); break;
        case 4: help(a); break;
        case 5: gate_.showWarning(a); break;
        case 6: codesVault().close(); break;
        default: break;
        }
    }));
}

void CodesScene::update(App& app, const Input& in, float dt)
{
    const bool ready = gate_.update(app, in);
    if (ready != wasReady_) {
        wasReady_ = ready;
        refreshCodes(true);
        if (!ready) wipeCodes();
    }
    if (!ready) return;
    if (!settings().homeZoneSet && !clockWarned_ && !debugDemo()) {   // once per visit
        clockWarned_ = true;
        app.push(std::make_unique<DialogScene>("Set your time zone",
            "Folio doesn't know which time zone the 3DS clock is set to, so these codes assume it shows UTC and are "
            "probably wrong. Set it in the menu (Time zone).", "Set it now", "Later", [](App& a, bool ok) {
                if (ok) a.push(std::make_unique<ZonePickerScene>(ZonePickerScene::HomeZone));
            }));
        return;
    }
    if (pendingAdd_) { pendingAdd_ = false; add(app); return; }
    if (!pendingScan_.empty()) {
        std::string uri;
        uri.swap(pendingScan_);
        codesqr::offer(app, uri, addScanned);
        return;
    }
    refreshCodes(false);

    const bool backTap = back_.update(in);
    const int picked = list_.update(in, dt);
    if (picked >= 0 && picked < (int)codes::all().size()) {
        OtpEntry& e = codes::all()[picked];
        if (e.account.counterBased) {   // HOTP: a new code each time you ask
            uint32_t c = 0;
            if (vault::code(e.account, 0, c)) {
                e.account.counter++;
                codes::save();
                refreshCodes(true);
                shown_[picked].now = otp::groupCode(otp::formatCode(c, e.account.digits));
                sound::play(Sfx::Tap);
            }
        } else {
            accountMenu(app, e.id);
        }
        return;
    }
    held_ = in.holdingIn(kAddX, kAddY, kAddW, kAddH) ? 0 : in.holdingIn(40, kAddY, 186, kAddH) ? 1 : -1;
    if (in.pressed(KEY_X) || in.tappedIn(kAddX, kAddY, kAddW, kAddH)) { add(app); return; }
    if (in.tappedIn(40, kAddY, 186, kAddH)) { app.push(std::make_unique<ClockCorrectionScene>()); return; }
    if (list_.longPressed() >= 0) { accountMenu(app, selectedId()); return; }
    if (in.pressed(KEY_Y) || in.pressed(KEY_SELECT)) { appMenu(app); return; }
    if (in.pressed(KEY_B) || backTap) { sound::play(Sfx::Close); app.pop(); }
}

void CodesScene::drawTop(Gfx& g)
{
    if (!gate_.ready()) { gate_.drawLockedTop(g); return; }
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 28, 372, 204);
    g.setDepth(depth::kContent);
    // The clock first: everything depends on it.
    const std::string utc = vaulttime::formatUtc(utcMs_);
    g.text(utc.c_str(), 30, 36, 0.62f, kInk);
    g.text("Check against a phone", 370, 42, 0.4f, kInkSoft, Align::Right);
    g.textFit(zoneText().c_str(), 30, 60, 340, 0.4f, settings().homeZoneSet ? kInkSoft : kDanger);
    const std::string corr = correctionText();
    if (!corr.empty()) g.text(corr.c_str(), 370, 60, 0.4f, kAccentCodes, Align::Right);
    g.rect(30, 78, 340, 1, inkA(0x18));

    const int id = selectedId();
    const OtpEntry* e = codes::find(id);
    if (!e) {
        g.text("No accounts yet", 200, 110, 0.62f, kInkSoft, Align::Center);
        g.text("Press  or tap + Add", 200, 140, 0.45f, kInkSoft, Align::Center);
    } else {
        const otp::Account& a = e->account;
        const size_t i = std::min((size_t)list_.selected(), shown_.size() - 1);
        g.textFit(label(a).c_str(), 200, 86, 340, 0.6f, kInk, Align::Center);
        if (!a.issuer.empty() && !a.name.empty()) g.textFit(a.name.c_str(), 200, 108, 340, 0.44f, kInkSoft, Align::Center);
        const std::string& code = shown_.empty() ? std::string() : shown_[i].now;
        g.setDepth(depth::kHero);
        if (a.counterBased && code.empty()) g.text("Tap it for a code", 200, 136, 0.6f, kInkSoft, Align::Center);
        else g.text(code.c_str(), 200, 126, 1.25f, kInk, Align::Center);
        g.setDepth(depth::kContent);
        if (!a.counterBased) {
            const int64_t t = utcMs_ / 1000;
            const int left = otp::secondsLeft(t, a.period);
            const float frac = ((float)(a.period * 1000) - (float)(utcMs_ % (a.period * 1000))) / (a.period * 1000.0f);
            g.roundRect(80, 172, 240, 6, 3, inkA(0x18));
            g.roundRect(80, 172, std::max(6.0f, 240 * frac), 6, 3, left <= kNextShownAt ? kDanger : kAccentCodes);
            char buf[48];
            snprintf(buf, sizeof buf, "%d s left", left);
            g.text(buf, 200, 182, 0.42f, kInkSoft, Align::Center);
            if (left <= kNextShownAt && !shown_.empty())
                g.text(("Next: " + shown_[i].next).c_str(), 200, 196, 0.48f, kInk, Align::Center);
        }
    }
    g.text("Codes use the 3DS clock. Never your only 2FA: keep recovery codes elsewhere.", 200, 214, 0.37f, kInkSoft,
           Align::Center);
}

void CodesScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    if (!gate_.ready()) { gate_.drawLockedBottom(g); return; }
    // The UTC clock (tap: clock correction) and + Add.
    const u32 bg = held_ == 1 ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xE8));
    g.roundRect(40, kAddY, 186, kAddH, 13, bg);
    focus::add(40, kAddY, 186, kAddH);
    const std::string corr = settings().otpCorrection ? " (" + std::to_string(settings().otpCorrection) + " s)" : "";
    g.textFit((vaulttime::formatUtc(utcMs_) + corr).c_str(), 52, kAddY + 5, 166, 0.48f, kInk);
    drawChip(g, kAddX, kAddY, kAddW, kAddH, "+ Add", true, held_ == 0, kAccentCodes);

    const auto& all = codes::all();
    if (all.empty()) {
        drawEmptyState(g, 160, kListY + kListH * 0.5f, "No accounts", "Tap + Add and type a secret key");
    } else {
        const int pressed = list_.pressedRow();
        const int64_t t = utcMs_ / 1000;
        list_.draw(g, [&](Gfx& g, int i, float x, float y, float w, float h, bool sel) {
            if (i >= (int)all.size() || i >= (int)shown_.size()) return;
            const otp::Account& a = all[i].account;
            g.roundRect(x + 2, y + 2, w - 10, h - 4, 10,
                        sel ? ui(hex(0xFFFFFF, 0xF0)) : (i == pressed ? ui(hex(0xFFFFFF, 0xC0)) : ui(hex(0xFFFFFF, 0x80))));
            g.textFit(label(a).c_str(), x + 12, y + 4, 130, 0.44f, kInk);
            if (!a.name.empty() && !a.issuer.empty()) g.textFit(a.name.c_str(), x + 12, y + 22, 130, 0.36f, kInkSoft);
            const std::string& code = shown_[i].now;
            if (a.counterBased) {
                g.text(code.empty() ? "Tap for a code" : code.c_str(), x + w - 18, y + (code.empty() ? 16 : 8),
                       code.empty() ? 0.42f : 0.8f, code.empty() ? kInkSoft : kInk, Align::Right);
                return;
            }
            const int left = otp::secondsLeft(t, a.period);
            const bool soon = left <= kNextShownAt;
            g.text(code.c_str(), x + w - 50, y + (soon ? 2 : 7), soon ? 0.68f : 0.8f, kInk, Align::Right);
            if (soon) g.text(("next " + shown_[i].next).c_str(), x + w - 50, y + 30, 0.34f, kInkSoft, Align::Right);
            // Countdown ring: the part left of this period.
            const float cx = x + w - 28, cy = y + h * 0.5f;
            const float frac = ((float)(a.period * 1000) - (float)(utcMs_ % (a.period * 1000))) / (a.period * 1000.0f);
            g.ring(cx, cy, 8, 12, inkA(0x18));
            const float a0 = -1.5707963f;
            g.pie(cx, cy, 12, a0, a0 + frac * 6.2831853f, soon ? kDanger : kAccentCodes, 24);
            g.circle(cx, cy, 8, sel ? ui(hex(0xFFFFFF, 0xF0)) : ui(hex(0xFFFFFF)));
        });
    }
    g.text(" Menu: clock, time zone, help   Hold: account", 160, 222, 0.36f, kInkSoft, Align::Center);
}

// ===================================================== ClockCorrectionScene

namespace {
const int kSteps[] = {-10, -1, 1, 10};
}

void ClockCorrectionScene::update(App& app, const Input& in, float)
{
    const bool backTap = back_.update(in);
    held_ = -1;
    for (int i = 0; i < 4; i++) {
        const float x = 12 + i * 76;
        if (in.holdingIn(x, 110, 68, 40)) held_ = i;
        if (in.tappedIn(x, 110, 68, 40)) {
            settings().otpCorrection = std::clamp(settings().otpCorrection + kSteps[i], -3600, 3600);
            if (!debugDemo()) settings().save();
            sound::play(Sfx::Tap);
        }
    }
    if (in.holdingIn(110, 166, 100, 32)) held_ = 4;
    if (in.tappedIn(110, 166, 100, 32)) {
        settings().otpCorrection = 0;
        if (!debugDemo()) settings().save();
        sound::play(Sfx::Toggle);
    }
    if (in.pressed(KEY_B) || backTap) { sound::play(Sfx::Close); app.pop(); }
}

void ClockCorrectionScene::drawTop(Gfx& g)
{
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 28, 372, 204);
    g.setDepth(depth::kContent);
    g.text("Clock correction", 30, 38, 0.62f, kInk);
    g.setDepth(depth::kHero);
    g.text(vaulttime::formatUtc(codesUtcMs()).c_str(), 200, 72, 1.1f, kInk, Align::Center);
    g.setDepth(depth::kContent);
    g.textWrapped("Make this UTC time match a phone's (search \"UTC time\" on it) to the second. Seconds you add "
                  "or take away here count only for 2FA codes; the 3DS clock is not changed. If it's hours off, "
                  "fix the time zone or the 3DS clock in System Settings instead.",
                  30, 120, 0.44f, kInkSoft, 340);
    g.text(zoneText().c_str(), 30, 206, 0.4f, settings().homeZoneSet ? kInkSoft : kDanger);
}

void ClockCorrectionScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    g.text("Clock correction", kBackRight + 6, 9, 0.55f, kInk);
    char buf[32];
    snprintf(buf, sizeof buf, "%+d s", settings().otpCorrection);
    g.text(buf, 160, 54, 1.0f, settings().otpCorrection ? kAccentCodes : kInk, Align::Center);
    static const char* const kLabels[] = {"-10 s", "-1 s", "+1 s", "+10 s"};
    for (int i = 0; i < 4; i++) {
        drawButton(g, 12 + i * 76, 110, 68, 40, kLabels[i], held_ == i, kAccentCodes);
        focus::add(12 + i * 76, 110, 68, 40);
    }
    drawButton(g, 110, 166, 100, 32, "Reset", held_ == 4, kInkSoft);
    focus::add(110, 166, 100, 32);
}
