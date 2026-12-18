#include "qr/QrScannerScene.hpp"

#include <3ds.h>
#include <cstdio>
#include <memory>

#include "apps/CodesScene.hpp"
#include "apps/DataStores.hpp"
#include "apps/QuickActions.hpp"
#include "apps/TransferMath.hpp"
#include "apps/VaultUi.hpp"
#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/Date.hpp"
#include "core/DebugOpen.hpp"
#include "core/Input.hpp"
#include "core/Settings.hpp"
#include "core/Sound.hpp"
#include "qr/QrFormats.hpp"
#include "qr/QrScanScene.hpp"
#include "qr/QrShare.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "scenes/DialogScene.hpp"
#include "scenes/TextEditScene.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

using namespace theme;

namespace {
const u32 kAccentQr = hex(0x0F7896);
constexpr float kBtnX = 8, kBtnW = 304, kBtnH = 38, kBtnY0 = 76, kBtnGap = 44;
constexpr float kMakeX = 8, kMakeY = 196, kMakeW = 148, kMakeH = 36;
constexpr float kHelpX = 164, kHelpY = 196, kHelpW = 148, kHelpH = 36;
constexpr size_t kNoteMax = 4000;   // as the Notes editor

int zoneOffset()
{
    const Settings& s = settings();
    return s.homeZoneSet ? s.homeUtcOffset + (s.homeDst ? 60 : 0) : 0;
}

std::string hm(int minutes)
{
    char b[16];
    rtc::formatHM(b, sizeof b, minutes / 60, minutes % 60, settings().use24h);
    return b;
}

std::string accountLabel(const otp::Account& a)
{
    if (!a.issuer.empty() && !a.name.empty()) return a.issuer + " (" + a.name + ")";
    if (!a.issuer.empty()) return a.issuer;
    return a.name.empty() ? "an account" : a.name;
}

#ifdef FOLIO_AUTOOPEN
// Debug builds: AUTOOPEN=qr/fake/<kind> makes the camera show one of these.
const char* demoPayload()
{
    if (debugFlag("/url")) return "https://example.com/folio/welcome?ref=3ds";
    if (debugFlag("/vcard"))
        return "BEGIN:VCARD\r\nVERSION:3.0\r\nN:Rivera;Sam;;;\r\nFN:Sam Rivera\r\nORG:Example Co\r\n"
               "TEL;TYPE=CELL:+1 555 0100\r\nEMAIL:sam@example.com\r\nADR;TYPE=HOME:;;12 Elm St;Springfield;;12345;\r\n"
               "BDAY:1990-04-12\r\nNOTE:Met at the book club\r\nEND:VCARD";
    if (debugFlag("/mecard")) return "MECARD:N:Lee,Jordan;TEL:+15550111;EMAIL:jordan@example.org;NOTE:Climbing gym;;";
    if (debugFlag("/event"))
        return "BEGIN:VEVENT\r\nSUMMARY:Team lunch\r\nDTSTART:20261218T120000\r\nDTEND:20261218T133000\r\n"
               "LOCATION:Noodle Bar\r\nDESCRIPTION:Bring the gift card\r\nEND:VEVENT";
    if (debugFlag("/wifi")) return "WIFI:T:WPA;S:Home Network;P:correct horse battery;;";
    if (debugFlag("/otp"))
        return "otpauth://totp/Example%20Mail:alex%40example.com?secret=JBSWY3DPEHPK3PXP&issuer=Example%20Mail";
    if (debugFlag("/text"))
        return "Shopping for the party:\n- paper plates\n- 2 bags of ice\n- candles\n- napkins\n- lemonade\n"
               "- birthday banner\n- tape\nAsk Dana about the speaker.";
    return nullptr;
}
#endif
} // namespace

QrScannerScene::QrScannerScene()
{
#ifdef FOLIO_AUTOOPEN
    if (const char* p = demoPayload()) qrscan::fakeFrom(cam_, p);
#endif
}

QrScannerScene::~QrScannerScene()
{
    cam_.stop();
    clearResult();
}

void QrScannerScene::drawOffscreen(Gfx&)
{
    if (scanning_) cam_.updateTexture();
}

void QrScannerScene::clearResult()
{
    qrimg::wipe(text_);
    qrimg::wipe(link_.url);
    link_ = {};
    card_ = {};   // contact and event details aren't secret, but are cleared all the same
    event_ = {};
    qrimg::wipe(wifi_.password);
    wifi_ = {};
    otpLabel_.clear();
    otpProblem_.clear();
    showPassword_ = false;
    scroll_.reset();
}

void QrScannerScene::scanAgain()
{
    clearResult();
    scanning_ = true;
    held_ = -1;
    cam_.start();
}

void QrScannerScene::got(std::string& text)
{
    clearResult();
    text_.swap(text);
    qrimg::wipe(text);
    kind_ = qr::classify(text_);
    switch (kind_) {
    case qr::Kind::Url:
        if (!qr::parseLink(text_, link_)) kind_ = qr::Kind::Text;
        break;
    case qr::Kind::Contact:
        if (!qr::parseContact(text_, card_)) kind_ = qr::Kind::Text;
        break;
    case qr::Kind::Event:
        if (!qr::parseEvent(text_, zoneOffset(), event_)) kind_ = qr::Kind::Text;
        break;
    case qr::Kind::Wifi:
        if (!qr::parseWifi(text_, wifi_)) kind_ = qr::Kind::Text;
        break;
    case qr::Kind::Otp: {
        otp::Account a;
        std::string why;
        if (otp::parseUri(text_, a, why)) otpLabel_ = accountLabel(a);
        else otpProblem_ = why;
        qrimg::wipe(a.secret);
        break;
    }
    case qr::Kind::OtpMigration: {
        qr::Migration m;
        std::string why;
        if (qr::parseMigration(text_, m, why)) {
            char b[64];
            snprintf(b, sizeof b, "%d account%s", (int)m.accounts.size(), m.accounts.size() == 1 ? "" : "s");
            otpLabel_ = b;
        } else {
            otpProblem_ = why;
        }
        for (auto& a : m.accounts) qrimg::wipe(a.secret);
        break;
    }
    case qr::Kind::Text: break;
    }
}

int QrScannerScene::actionCount() const
{
    switch (kind_) {
    case qr::Kind::Wifi:
    case qr::Kind::Url: return 3;
    case qr::Kind::Otp:
    case qr::Kind::OtpMigration: return otpProblem_.empty() ? 2 : 1;
    default: return 2;
    }
}

QrScannerScene::Act QrScannerScene::action(int i) const
{
    if (i == actionCount() - 1) return Act::ScanAgain;
    switch (kind_) {
    case qr::Kind::Contact: return Act::AddContact;
    case qr::Kind::Event: return Act::AddEvent;
    case qr::Kind::Wifi: return i == 0 ? Act::ShowPassword : Act::SaveNote;
    case qr::Kind::Url: return i == 0 ? Act::OpenBrowser : Act::SaveNote;
    case qr::Kind::Otp:
    case qr::Kind::OtpMigration: return Act::OpenCodes;
    default: return Act::SaveNote;
    }
}

const char* QrScannerScene::actionLabel(int i) const
{
    switch (action(i)) {
    case Act::OpenBrowser: return "Open in Internet Browser";
    case Act::SaveNote: return "Save as note";
    case Act::AddContact: return "Add to Contacts";
    case Act::AddEvent: return "Add to Calendar";
    case Act::OpenCodes: return "Add in 2FA Codes";
    case Act::ShowPassword:
        return wifi_.password.empty() ? "No password" : showPassword_ ? "Hide the password" : "Show the password";
    case Act::ScanAgain: return "Scan another";
    }
    return "";
}

void QrScannerScene::saveNote(App& app, const std::string& body)
{
    Note n;
    n.id = notes::newId();
    n.body = web::cleanText(body, kNoteMax, true);
    n.modified = (long long)rtc::nowMs();
    notes::all().push_back(n);
    notes::sort();
    notes::save();
    qrimg::wipe(n.body);
    sound::play(Sfx::Success);
    app.toast("Saved to Notes");
}

void QrScannerScene::act(App& app, Act a)
{
    switch (a) {
    case Act::OpenBrowser: {
        // The console's Internet Browser, as the HOME Menu's own QR reader
        // opens links: it reads the address from the start of its parameter
        // block (3dbrew, Internet Browser). Only on this tap, never by itself;
        // parseLink only lets http(s) through. Folio waits until it closes.
        if (link_.url.empty() || link_.url.size() >= 1024) return;
        std::vector<char> param(link_.url.begin(), link_.url.end());
        param.resize(1024, '\0');
        sound::play(Sfx::Open);
        aptLaunchSystemApplet(APPID_WEB, param.data(), param.size(), 0);
        std::fill(param.begin(), param.end(), '\0');
        return;
    }
    case Act::ScanAgain:
        sound::play(Sfx::Tap);
        scanAgain();
        return;
    case Act::ShowPassword:
        if (wifi_.password.empty()) return;
        showPassword_ = !showPassword_;
        sound::play(Sfx::Toggle);
        return;
    case Act::SaveNote: {
        if (kind_ == qr::Kind::Wifi) {
            std::string body = "Wi-Fi: " + wifi_.ssid + "\nSecurity: " + qr::wifiSecurity(wifi_);
            if (!wifi_.password.empty()) body += "\nPassword: " + wifi_.password;
            const std::string msg = settings().encryptData
                ? "The note will hold the password. Folio's data encryption is on, so it is stored encrypted."
                : "The note will hold the password, and notes aren't encrypted unless Folio's data encryption is on "
                  "(Settings). Anyone with the SD card could read it.";
            app.push(std::make_unique<DialogScene>("Save the Wi-Fi password?", msg, "Save", "Cancel",
                [this, body](App& b, bool ok) mutable {
                    if (ok) saveNote(b, body);
                    qrimg::wipe(body);
                }));
            qrimg::wipe(body);
            return;
        }
        saveNote(app, kind_ == qr::Kind::Url ? link_.url : text_);
        return;
    }
    case Act::AddContact: {
        Contact c;
        c.id = contacts::newId();
        c.first = card_.first;
        c.last = card_.last;
        c.company = card_.company;
        c.mobile = card_.mobile;
        c.home = card_.home;
        c.work = card_.work;
        c.email = card_.email;
        c.address = card_.address;
        c.birthday = card_.birthday;
        c.notes = card_.notes;
        contacts::all().push_back(c);   // always a new contact
        contacts::sort();
        contacts::save();
        sound::play(Sfx::Success);
        app.toast(("Added " + c.displayName() + " to Contacts").c_str());
        return;
    }
    case Act::AddEvent: {
        Event e;
        e.id = events::newId();
        e.title = event_.title;
        e.notes = event_.notes;
        e.date = event_.date;
        e.allDay = event_.allDay;
        e.start = event_.start;
        e.end = event_.end;
        e.repeat = event_.repeat;
        events::all().push_back(e);
        events::save();
        sound::play(Sfx::Success);
        app.toast(("Added to Calendar: " + date::formatShort(e.date)).c_str());
        return;
    }
    case Act::OpenCodes: {
        // Only 2FA Codes keeps it: it asks for its password, then shows what
        // it would add for a yes or no.
        std::string uri = text_;
        clearResult();
        cam_.stop();
        quick::openApp<CodesScene>(app)->requestScanned(uri);
        qrimg::wipe(uri);
        return;
    }
    }
}

void QrScannerScene::help(App& app)
{
    sound::play(Sfx::Open);
    // The scrolling help screen: a dialog card can't fit this much text.
    app.push(std::make_unique<VaultWarningScene>("QR Scanner help", IconId::Qr, kAccentQr, std::vector<WarnSection>{
        {"Scanning", "Point the outer camera at a QR code, 10–20 cm away in good light; it reads by itself. Links, "
                     "contacts, events, Wi-Fi networks and 2FA setup codes get their own buttons; anything else "
                     "shows as text. A link opens in the Internet Browser only if you tap Open; the 3DS's browser is old, so some sites won't load."},
        {"Nothing is kept", "There is no scan history: what a code said is wiped when you scan another or leave. "
                            "2FA setup codes only ever go to 2FA Codes."},
        {"Making a code", "Make a QR code shows text, a link, a Wi-Fi network or a contact card for a phone to "
                          "scan. Items in Contacts, Calendar, Notes, Lists and To-Do can be shown as one too: "
                          "Share… in their menus, then Show as QR code."},
    }, false, nullptr));
}

void QrScannerScene::makeMenu(App& app)
{
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>("Make a QR code",
        std::vector<std::string>{"Text", "Link", "Wi-Fi network", "Contact card"}, [](App& a, int c) {
            if (c == 0) {
                a.push(std::make_unique<TextEditScene>("Text for the code", "", TextEditScene::MultiLine, 800,
                    [](App& b, bool ok, const std::string& t) {
                        if (!ok || t.empty()) return;
                        qrshare::ShareItem it;
                        it.kind = "Text";
                        it.title = t.substr(0, t.find('\n'));
                        it.text = t;
                        qrshare::show(b, std::move(it));
                    }));
            } else if (c == 1) {
                a.push(std::make_unique<TextEditScene>("Link (https://...)", "https://", TextEditScene::SingleLine, 600,
                    [](App& b, bool ok, const std::string& t) {
                        if (!ok) return;
                        std::string url = t;
                        if (url.find("://") == std::string::npos) url = "https://" + url;
                        qr::Link l;
                        if (!qr::parseLink(url, l)) {
                            sound::play(Sfx::Error);
                            b.toast("That isn't a web link (https://...)");
                            return;
                        }
                        qrshare::ShareItem it;
                        it.kind = "Link";
                        it.title = l.url;
                        it.text = l.url;
                        qrshare::show(b, std::move(it));
                    }));
            } else if (c == 2) {
                a.push(std::make_unique<TextEditScene>("Network name (SSID)", "", TextEditScene::SingleLine, 32,
                    [](App& b, bool ok, const std::string& ssid) {
                        if (!ok || ssid.empty()) return;
                        b.push(std::make_unique<ActionSheetScene>("Security",
                            std::vector<std::string>{"WPA/WPA2/WPA3 (most networks)", "WEP (old)", "None (open)"},
                            [ssid](App& c2, int s) {
                                if (s < 0) return;
                                const char* type = s == 0 ? "WPA" : s == 1 ? "WEP" : "nopass";
                                auto done = [ssid, type](App& d, const std::string& pw) {
                                    qrshare::ShareItem it;
                                    it.kind = "Wi-Fi network";
                                    it.title = ssid;
                                    it.text = qrfmt::wifi(ssid, pw, type, false);
                                    qrshare::show(d, std::move(it));
                                };
                                if (s == 2) { done(c2, ""); return; }
                                auto ed = std::make_unique<TextEditScene>("Password", "", TextEditScene::SingleLine, 63,
                                    [done](App& d, bool ok2, const std::string& pw) {
                                        if (ok2 && !pw.empty()) done(d, pw);
                                    });
                                ed->setPrivacy(TextEditScene::Private);
                                c2.push(std::move(ed));
                            }));
                    }));
            } else if (c == 3) {
                std::vector<std::string> names{"Type a name, phone and email"};
                std::vector<int> ids{-1};
                for (const Contact& k : contacts::all()) {
                    names.push_back(k.displayName());
                    ids.push_back(k.id);
                }
                a.push(std::make_unique<ActionSheetScene>("Whose card? (yours)", names, [ids](App& b, int p) {
                    if (p < 0 || p >= (int)ids.size()) return;
                    if (ids[p] >= 0) {
                        if (const Contact* k = contacts::find(ids[p])) qrshare::show(b, qrshare::fromContact(*k));
                        return;
                    }
                    b.push(std::make_unique<TextEditScene>("Name", "", TextEditScene::SingleLine, 60,
                        [](App& c2, bool ok, const std::string& name) {
                            if (!ok || name.empty()) return;
                            c2.push(std::make_unique<TextEditScene>("Phone (optional)", "", TextEditScene::SingleLine, 30,
                                [name](App& d, bool ok2, const std::string& phone) {
                                    if (!ok2) return;
                                    d.push(std::make_unique<TextEditScene>("Email (optional)", "",
                                        TextEditScene::SingleLine, 80, [name, phone](App& e, bool ok3, const std::string& mail) {
                                            if (!ok3) return;
                                            Contact k;
                                            const size_t sp = name.rfind(' ');
                                            k.first = sp == std::string::npos ? name : name.substr(0, sp);
                                            if (sp != std::string::npos) k.last = name.substr(sp + 1);
                                            k.mobile = phone;
                                            k.email = mail;
                                            qrshare::show(e, qrshare::fromContact(k));
                                        }));
                                }));
                        }));
                }));
            }
        }));
}

void QrScannerScene::update(App& app, const Input& in, float dt)
{
    time_ += dt;
    const bool backTap = back_.update(in);
    if (scanning_) {
        if (cam_.state() == QrCamera::State::Off || cam_.away()) cam_.start();
        qrimg::Result r;
        if (cam_.takeResult(r)) {
            if (debugFlag("/hold")) {   // debug: keep decoding, for timings and preview shots
                qrimg::wipe(r.payload);
                cam_.resumeDecoding();
            } else {
                cam_.stop();   // no camera while reading the result
                std::string text = qr::sanitize(r.payload, r.eci);
                qrimg::wipe(r.payload);
                sound::play(Sfx::Success);
                got(text);
                scanning_ = false;
                return;
            }
        }
        held_ = in.holdingIn(kMakeX, kMakeY, kMakeW, kMakeH) ? 0 : in.holdingIn(kHelpX, kHelpY, kHelpW, kHelpH) ? 1 : -1;
        if (in.pressed(KEY_X) || in.tappedIn(kMakeX, kMakeY, kMakeW, kMakeH)) { makeMenu(app); return; }
        if (in.pressed(KEY_Y) || in.tappedIn(kHelpX, kHelpY, kHelpW, kHelpH)) { help(app); return; }
    } else {
        scroll_.update(dt);
        const int n = actionCount();
        held_ = -1;
        for (int i = 0; i < n; i++)
            if (in.holdingIn(kBtnX, kBtnY0 + i * kBtnGap, kBtnW, kBtnH)) held_ = i;
        for (int i = 0; i < n; i++)
            if (in.tappedIn(kBtnX, kBtnY0 + i * kBtnGap, kBtnW, kBtnH)) { act(app, action(i)); return; }
        if (in.pressed(KEY_A)) { act(app, action(0)); return; }
        if (in.pressed(KEY_X)) { act(app, Act::ScanAgain); return; }
    }
    if (in.pressed(KEY_B) || backTap) {
        sound::play(Sfx::Close);
        if (!scanning_) { scanAgain(); return; }
        cam_.stop();
        app.pop();
    }
}

void QrScannerScene::drawTop(Gfx& g)
{
    if (scanning_) { qrscan::drawTop(g, cam_, kAccentQr, time_); return; }
    g.setDepth(depth::kPanel);
    drawPanel(g, 12, 26, 376, 208);
    g.setDepth(depth::kContent);
    g.text(qr::kindName(kind_), 28, 32, 0.45f, g_dark ? hex(0x38B6D6) : kAccentQr);
    float y = scroll_.begin(g, 28, 54, 350, 172);
    const float w = 340;
    auto line = [&](const char* label, const std::string& v) {
        if (v.empty()) return;
        y = scroll_.text(g, std::string(label) + ": " + v, 28, y, w, 0.5f, kInk) + 4;
    };
    switch (kind_) {
    case qr::Kind::Url:
        if (!link_.title.empty()) y = scroll_.text(g, link_.title, 28, y, w, 0.6f, kInk) + 6;
        y = scroll_.text(g, link_.url, 28, y, w, 0.55f, kInk) + 10;
        y = scroll_.text(g, "Check the whole address before you open it.", 28, y, w, 0.42f, kInkSoft);
        break;
    case qr::Kind::Contact:
        y = scroll_.text(g, qr::cardName(card_), 28, y, w, 0.65f, kInk) + 6;
        line("Company", card_.company);
        line("Mobile", card_.mobile);
        line("Home", card_.home);
        line("Work", card_.work);
        line("Email", card_.email);
        line("Address", card_.address);
        if (card_.birthday) {
            const date::Ymd b = date::unpack(card_.birthday);
            char s[48];
            if (b.y) snprintf(s, sizeof s, "%s %d, %d", date::monthShort(b.m), b.d, b.y);
            else snprintf(s, sizeof s, "%s %d", date::monthShort(b.m), b.d);
            line("Birthday", s);
        }
        line("Notes", card_.notes);
        break;
    case qr::Kind::Event: {
        y = scroll_.text(g, event_.title, 28, y, w, 0.65f, kInk) + 6;
        std::string when = date::formatLong(event_.date);
        if (event_.allDay) when += ", all day";
        else when += ", " + hm(event_.start) + " – " + hm(event_.end);
        line("When", when);
        if (event_.utc) y = scroll_.text(g, "Times moved from UTC into your time zone.", 28, y, w, 0.42f, kInkSoft) + 4;
        if (event_.zoned)
            y = scroll_.text(g, "Times are as written in the code's own time zone.", 28, y, w, 0.42f, kDanger) + 4;
        if (event_.repeat) line("Repeats", events::repeatName(event_.repeat));
        line("Notes", event_.notes);
        break;
    }
    case qr::Kind::Wifi:
        y = scroll_.text(g, wifi_.ssid.empty() ? std::string("(no network name)") : wifi_.ssid, 28, y, w, 0.65f, kInk) + 6;
        line("Security", qr::wifiSecurity(wifi_));
        if (!wifi_.password.empty())
            line("Password", showPassword_ ? wifi_.password : std::string("•••••••• (tap Show)"));
        if (wifi_.hidden) y = scroll_.text(g, "A hidden network: type its name when joining.", 28, y, w, 0.42f, kInkSoft) + 4;
        y = scroll_.text(g, "The 3DS joins networks in System Settings; Folio can't do it for you.", 28, y, w, 0.42f,
                         kInkSoft);
        break;
    case qr::Kind::Otp:
    case qr::Kind::OtpMigration:
        y = scroll_.text(g, "A 2FA setup code", 28, y, w, 0.65f, kInk) + 6;
        if (otpProblem_.empty()) {
            y = scroll_.text(g, (kind_ == qr::Kind::Otp ? "For " : "From Google Authenticator: ") + otpLabel_, 28, y, w,
                             0.5f, kInk) + 8;
            y = scroll_.text(g, "It holds a secret key. It goes only to 2FA Codes, behind its password, and you "
                                "confirm before anything is saved.", 28, y, w, 0.44f, kInkSoft);
        } else {
            y = scroll_.text(g, "It can't be used: " + otpProblem_ + ".", 28, y, w, 0.5f, kDanger);
        }
        break;
    case qr::Kind::Text:
        y = scroll_.text(g, text_, 28, y, w, 0.5f, kInk);
        break;
    }
    scroll_.end(g, y);
}

void QrScannerScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    if (scanning_) {
        g.text("Scan a QR code", kBackRight + 4, 10, 0.55f, kInk);
        drawPanel(g, 8, 44, 304, 142);
        const char* st = qrscan::statusText(cam_);
        if (*st) {
            g.textWrapped(st, 20, 56, 0.48f, kDanger, 280);
        } else {
            g.textWrapped("Point the outer camera at the code and keep it inside the corners. It reads by itself.", 20,
                          56, 0.46f, kInk, 280);
            g.textWrapped("Nothing is kept: no scan history.", 20, 130, 0.42f, kInkSoft, 280);
        }
        qrscan::drawTiming(g, cam_, 20, 160);
        drawButton(g, kMakeX, kMakeY, kMakeW, kMakeH, "Make a code", held_ == 0, kAccentQr);
        drawButton(g, kHelpX, kHelpY, kHelpW, kHelpH, "Help", held_ == 1, kAccentQr);
        return;
    }
    g.text("What it says", kBackRight + 4, 10, 0.55f, kInk);
    g.textWrapped(kind_ == qr::Kind::Text || kind_ == qr::Kind::Url
                      ? "Scroll the top screen with the Circle Pad."
                      : "Nothing is saved unless you choose to.", 14, 48, 0.42f, kInkSoft, 292);
    for (int i = 0; i < actionCount(); i++)
        drawButton(g, kBtnX, kBtnY0 + i * kBtnGap, kBtnW, kBtnH, actionLabel(i), held_ == i, kAccentQr);
    drawHints(g, " First button   Scan another   Back");
}
