#include "apps/SettingsScene.hpp"

#include <3ds.h>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "apps/CreditsScene.hpp"
#include "apps/DataStores.hpp"
#include "apps/InkRecorderScene.hpp"
#include "apps/JournalStore.hpp"
#include "apps/MemoStore.hpp"
#include "apps/ZonePickerScene.hpp"
#include "core/App.hpp"
#include "core/Backup.hpp"
#include "core/Date.hpp"
#include "core/Lock.hpp"
#include "core/Settings.hpp"
#include "core/Version.hpp"
#include "core/Sound.hpp"
#include "core/Storage.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "scenes/DialogScene.hpp"
#include "scenes/LockScene.hpp"
#include "ui/Focus.hpp"
#include "ui/Gfx.hpp"
#include "ui/Icons.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {
const u32 kAccentSet = hex(0x5E6E86);
enum Row { Clock24, DateOrder, Sounds, TimerSound, Suggest, ShakeUndo, Appearance, HomeGlance, Zone, LockRow, LockAfter, LockLid, BackupRow,
           BatteryRow, AdvancedRow, About, kRows };
const int kLockAfterChoices[] = {0, 1, 5, 15, 60};

const char* lockName()
{
    switch (lock::type()) {
    case lock::Pin: return "PIN";
    case lock::Pattern: return "Pattern";
    case lock::Password: return "Password";
    default: return "Off";
    }
}

std::string lockAfterName(int minutes)
{
    if (minutes == 0) return "Immediately";
    if (minutes == 60) return "After 1 hour";
    return "After " + std::to_string(minutes) + " min";
}

std::string zoneName()
{
    const Settings& s = settings();
    if (!s.homeZoneSet) return "Not set";
    const int off = s.homeUtcOffset + (s.homeDst ? 60 : 0);
    char buf[24];
    snprintf(buf, sizeof buf, "UTC%c%d:%02d", off < 0 ? '-' : '+', abs(off) / 60, abs(off) % 60);
    return buf;
}

// Verify the current secret, then run `then` with it.
void withVerify(App& app, const char* purpose, std::function<void(App&, const std::string&)> then)
{
    app.push(std::make_unique<LockScene>(LockScene::Verify, lock::type(), purpose,
        [then](App& a, bool ok, const std::string& secret) { if (ok) then(a, secret); }));
}

void setupNew(App& app, lock::Type type)
{
    const char* const kWhat[] = {"", "PIN", "pattern", "password"};
    app.push(std::make_unique<LockScene>(LockScene::Setup, type, std::string("New ") + kWhat[type],
        [type](App& a, bool ok, const std::string& secret) {
            if (!ok) return;
            // With encryption on, a new lock re-encrypts everything under a new key.
            bool saved = false;
            a.runBusy(settings().encryptData ? "Re-encrypting your data" : "Saving the new lock",
                      [&](const Progress& p) { saved = lock::set(type, secret, p); });
            if (saved) {
                sound::play(Sfx::Success);
                a.toast(type == lock::Pin ? "PIN lock is on" : type == lock::Password ? "Password lock is on" : "Pattern lock is on");
            } else {
                a.toast("Couldn't save the new lock");
            }
        }));
}
} // namespace

void backUpNow(App& app)
{
    int n = 0;
    std::string name;
    app.runBusy("Backing up", [&](const Progress& p) { name = backup::create(&n, "", p); });
    char msg[64];
    snprintf(msg, sizeof msg, name.empty() ? "Backup failed" : "Backed up %d files", n);
    if (!name.empty()) sound::play(Sfx::Success);
    app.toast(msg);
}

// ============================================================ SettingsScene

SettingsScene::SettingsScene()
{
    list_.setBounds(6, 38, 308, 196);
    list_.setRowHeight(32);
    list_.setCount(kRows);
    countBackups();
}

void SettingsScene::selectAbout() { list_.setSelected(About); }

void SettingsScene::countBackups()
{
    // Listing reads the SD card (and waits for pending saves): not every frame.
    backups_ = (int)backup::list().size();
}

void SettingsScene::backupMenu(App& app)
{
    app.push(std::make_unique<ActionSheetScene>("Backup & restore",
        std::vector<std::string>{"Back up now", "Restore a backup..."}, [](App& a, int c) {
            if (c == 0) {
                backUpNow(a);
            } else if (c == 1) {
                std::vector<std::string> names = backup::list();
                if (names.empty()) { a.toast("No backups yet"); return; }
                if (names.size() > 6) names.resize(6);
                std::vector<std::string> labels;
                for (const auto& n : names) labels.push_back(backup::describe(n));
                a.push(std::make_unique<ActionSheetScene>("Restore which backup?", labels, [names](App& a2, int k) {
                    if (k < 0) return;
                    const std::string name = names[k];
                    a2.push(std::make_unique<DialogScene>("Restore this backup?",
                        "Your current data is replaced with the copy from " + backup::describe(name) +
                        ". It's backed up first. Folio then closes; open it again to finish.",
                        "Restore", "Cancel", [name](App& a3, bool ok) {
                            if (!ok) return;
                            bool restored = false;
                            a3.runBusy("Restoring the backup",
                                       [&](const Progress& p) { restored = backup::restore(name, nullptr, p); });
                            if (restored) a3.quit();
                            else a3.toast("Restore failed. Your data was backed up first.");
                        }, true));
                }));
            }
        }));
}

void SettingsScene::lockMenu(App& app)
{
    if (!lock::enabled()) {
        app.push(std::make_unique<ActionSheetScene>("Password lock",
            std::vector<std::string>{"Use a PIN", "Use a pattern", "Use a password"}, [](App& a, int c) {
                if (c >= 0) setupNew(a, (lock::Type)(c + 1));
            }));
        return;
    }
    app.push(std::make_unique<ActionSheetScene>("Password lock",
        std::vector<std::string>{"Change to a new PIN", "Change to a new pattern", "Change to a new password",
                                 "!Turn off the lock"}, [](App& a, int c) {
            if (c < 0) return;
            if (c == 3 && settings().encryptData) {
                a.toast("Turn off encryption in Advanced first");
                return;
            }
            withVerify(a, c == 3 ? "Turn off the lock" : "Change the lock", [c](App& a2, const std::string&) {
                if (c == 3) {
                    if (lock::clear()) a2.toast("Lock is off");
                } else {
                    setupNew(a2, (lock::Type)(c + 1));
                }
            });
        }));
}

void SettingsScene::activate(App& app, int row)
{
    Settings& s = settings();
    switch (row) {
    case Clock24: s.use24h = !s.use24h; s.save(); sound::play(Sfx::Toggle); break;
    case DateOrder:
        sound::play(Sfx::Open);
        app.push(std::make_unique<ActionSheetScene>("Date order",
            std::vector<std::string>{"Dec 16, 2026 (month first)", "16 Dec 2026 (day first)"}, s.dayFirst ? 1 : 0,
            [](App&, int pick) {
                if (pick < 0) return;
                settings().dayFirst = pick == 1;
                settings().save();
                date::setDayFirst(settings().dayFirst);
            }));
        break;
    case Sounds: s.sounds = !s.sounds; s.save(); sound::play(Sfx::Toggle); break;
    case TimerSound: {   // pick from the list; the choice plays
        std::vector<std::string> names;
        for (int i = 0; i < sound::toneCount(); i++) names.push_back(sound::toneName(i));
        sound::play(Sfx::Open);
        app.push(std::make_unique<ActionSheetScene>("Timer sound", names, s.timerSound, [](App&, int pick) {
            if (pick < 0) return;
            settings().timerSound = pick;
            settings().save();
            sound::preview(pick);
        }));
        break;
    }
    case Suggest: s.wordSuggestions = !s.wordSuggestions; s.save(); sound::play(Sfx::Toggle); break;
    case ShakeUndo: s.shakeToUndo = !s.shakeToUndo; s.save(); sound::play(Sfx::Toggle); break;
    case Appearance:
        sound::play(Sfx::Open);
        app.push(std::make_unique<ActionSheetScene>("Appearance", std::vector<std::string>{"Light", "Dark", "Auto (dark from 8 PM to 7 AM)"},
                                                    s.theme % 3, [](App&, int pick) {
            if (pick < 0) return;
            settings().theme = pick;
            settings().save();
        }));
        break;
    case HomeGlance: s.homeGlance = !s.homeGlance; s.save(); sound::play(Sfx::Toggle); break;
    case Zone: sound::play(Sfx::Open); app.push(std::make_unique<ZonePickerScene>(ZonePickerScene::HomeZone)); break;
    case LockRow: lockMenu(app); break;
    case LockAfter: {
        int i = 0;
        std::vector<std::string> names;
        for (int k = 0; k < 5; k++) {
            if (kLockAfterChoices[k] == s.lockAfterMinutes) i = k;
            names.push_back(lockAfterName(kLockAfterChoices[k]));
        }
        sound::play(Sfx::Open);
        app.push(std::make_unique<ActionSheetScene>("Lock after sleep", names, i, [](App&, int pick) {
            if (pick < 0 || pick >= 5) return;
            settings().lockAfterMinutes = kLockAfterChoices[pick];
            settings().save();
        }));
        break;
    }
    case LockLid:
        if (!lock::enabled()) { app.toast("Set a lock in Password lock first"); sound::play(Sfx::Error); break; }
        s.lockOnLid = !s.lockOnLid; s.save(); sound::play(Sfx::Toggle);
        break;
    case BackupRow: backupMenu(app); break;
    case BatteryRow: s.batteryReminder = !s.batteryReminder; s.save(); sound::play(Sfx::Toggle); break;
    case AdvancedRow: sound::play(Sfx::Open); app.push(std::make_unique<AdvancedScene>()); break;
    case About: sound::play(Sfx::Open); app.push(std::make_unique<CreditsScene>()); break;
    default: break;
    }
}

void SettingsScene::update(App& app, const Input& in, float dt)
{
    const bool backTap = back_.update(in);
    int picked = list_.update(in, dt);
    if (picked >= 0) { activate(app, picked); return; }
    if ((in.pressed(KEY_B) || backTap)) {
        sound::stopPreview();
        sound::play(Sfx::Close);
        app.pop();
    }
}

void SettingsScene::drawTop(Gfx& g)
{
    struct Help { const char* title; const char* body; };
    static const Help kHelp[kRows] = {
        {"24-hour clock", "Show times as 18:30 instead of 6:30 PM, everywhere in Folio."},
        {"Date order", "Month first (Dec 16, 2026) or day first (16 Dec 2026), everywhere Folio writes a date out. "
                       "On first start Folio picks this, the clock and the Expenses currency to match your console's "
                       "country."},
        {"Sounds", "Taps, clicks and chimes. Alarms and timers always ring, even with sounds off."},
        {"Timer sound", "What a finished timer plays. Tap to choose from the list; each one plays when you pick it. "
                        "Rings start a little softer and swell to full volume within a few seconds. "
                        "Each alarm has its own sound: pick it when you edit the alarm."},
        {"Word suggestions", "A bar above the keyboard that finishes the word you're typing or fixes a typo. "
                             "It learns the words you save, kept with your other data."},
        {"Shake to undo", "While you type, shake the console to take back what you typed last. "
                          "Folio asks first, so a bump never changes anything."},
        {"Appearance", "Light, Dark, or Auto: dark from 8 PM to 7 AM, easier on the eyes at night."},
        {"Today on home screen", "Your next alarm, today's events, to-dos due, what's left of your budget and more, "
                                 "under the clock on the home screen. Turn it off for just the big clock."},
        {"Your time zone", "The console clock doesn't know its time zone. Set it so the World clock can show other cities correctly."},
        {"Password lock", "Ask for a PIN, pattern or password when Folio starts, when you press Lock (or SELECT on the home screen), and after sleep."},
        {"Lock after sleep", "How long the console can sleep (or sit in the HOME menu) before Folio locks again."},
        {"Lock when lid closes", "Lock as soon as you close the lid, however short the nap. It also locks while "
                                 "the nightstand clock keeps the console awake with the lid shut. Needs a password lock."},
        {"Backup & restore", "Copies everything (settings, alarms, tasks, contacts, notes, scribbles, events, "
                             "countdowns, habits and voice memos) "
                             "to a dated folder in sdmc:/3ds/Folio/backups. Restoring brings a copy back; "
                             "your current data is backed up first, just in case."},
        {"Low battery reminder", "When the battery runs low and the console isn't charging, Folio offers to back up "
                                 "your data. Once each time the battery runs down; plugging in starts over."},
        {"Advanced", "Optional data encryption. Most people don't need it."},
        {"About Folio", ""},
    };
    const int row = list_.selected();
    g.setDepth(depth::kPanel);
    drawPanel(g, 20, 30, 360, 196);
    g.setDepth(depth::kContent);
    g.text(kHelp[row].title, 40, 44, 0.75f, kInk);
    if (row != About) {
        g.textWrapped(kHelp[row].body, 40, 80, 0.52f, kInkSoft, 320);
        return;
    }
    char buf[96];
    g.text("Version " FOLIO_VERSION, 360, 50, 0.46f, kInkSoft, Align::Right);
    g.text("A pocket organizer for the Nintendo 3DS.", 40, 80, 0.5f, kInkSoft);
    const struct { const char* one; const char* many; size_t n; } counts[] = {
        {"task", "tasks", todos::all().size()},       {"contact", "contacts", contacts::all().size()},
        {"note", "notes", notes::all().size()},       {"event", "events", events::all().size()},
        {"countdown", "countdowns", countdowns::all().size()}, {"habit", "habits", habits::all().size()},
        {"voice memo", "voice memos", memos::all().size()},
        {"journal entry", "journal entries", journal::all().size()}};
    // Three columns.
    for (int i = 0; i < (int)(sizeof counts / sizeof counts[0]); i++) {
        const auto& c = counts[i];
        snprintf(buf, sizeof buf, "%u %s", (unsigned)c.n, c.n == 1 ? c.one : c.many);
        g.textFit(buf, 40 + i % 3 * 108, 104 + i / 3 * 18, 104, 0.46f, kInk);
    }
    g.text("Data folder", 40, 162, 0.42f, kInkSoft);
    g.text("sdmc:/3ds/Folio/", 40, 177, 0.5f, kInk);
    g.text("License", 256, 162, 0.42f, kInkSoft);
    g.text("GPL-3.0 (free software)", 256, 177, 0.5f, kInk);
    g.text(settings().encryptData ? "Personal data is encrypted" : "Data is stored as plain files", 40, 195, 0.42f, kInkSoft);
    // Folio is built on open-source software: credits and full licenses one tap away.
    drawPrompt(g, 40, 211, "\uE000", "Folio's license and open-source credits", kAccentDeep, 0.42f);
}

void SettingsScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    g.text("Settings", kBackRight + 6, 9, 0.55f, kInk);
    const Settings& s = settings();
    const int pressed = list_.pressedRow();
    list_.draw(g, [&](Gfx& g, int i, float x, float y, float w, float h, bool sel) {
        static const char* const kLabels[kRows] = {"24-hour clock", "Date order", "Sounds", "Timer sound", "Word suggestions", "Shake to undo", "Appearance", "Today on home screen", "Your time zone", "Password lock",
                                                   "Lock after sleep", "Lock when lid closes", "Backup & restore",
                                                   "Low battery reminder", "Advanced", "About Folio"};
        g.roundRect(x + 2, y + 2, w - 10, h - 4, 9,
                    sel ? ui(hex(0xFFFFFF, 0xF0)) : (i == pressed ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0x90))));
        g.text(kLabels[i], x + 14, y + (h - g.lineHeight(0.52f)) * 0.5f, 0.52f, kInk);
        const float vy = y + (h - g.lineHeight(0.46f)) * 0.5f;
        switch (i) {
        case Clock24: drawToggle(g, x + w - 58, y + 6, s.use24h, kAccentSet, false); break;
        case DateOrder: g.text(s.dayFirst ? "16 Dec" : "Dec 16", x + w - 18, vy, 0.46f, kInkSoft, Align::Right); break;
        case Sounds: drawToggle(g, x + w - 58, y + 6, s.sounds, kAccentSet, false); break;
        case TimerSound: g.text(sound::toneName(s.timerSound), x + w - 18, vy, 0.46f, kInkSoft, Align::Right); break;
        case Suggest: drawToggle(g, x + w - 58, y + 6, s.wordSuggestions, kAccentSet, false); break;
        case ShakeUndo: drawToggle(g, x + w - 58, y + 6, s.shakeToUndo, kAccentSet, false); break;
        case Appearance: {
            static const char* const kThemes[] = {"Light", "Dark", "Auto"};
            g.text(kThemes[s.theme % 3], x + w - 18, vy, 0.46f, kInkSoft, Align::Right);
            break;
        }
        case HomeGlance: drawToggle(g, x + w - 58, y + 6, s.homeGlance, kAccentSet, false); break;
        case Zone: g.text(zoneName().c_str(), x + w - 18, vy, 0.46f, kInkSoft, Align::Right); break;
        case LockRow: g.text(lockName(), x + w - 18, vy, 0.46f, lock::enabled() ? kAccentDeep : kInkSoft, Align::Right); break;
        case LockAfter:
            g.text(lockAfterName(s.lockAfterMinutes).c_str(), x + w - 18, vy, 0.46f,
                   lock::enabled() ? kInkSoft : fade(kInkSoft, 0.5f), Align::Right);
            break;
        case LockLid:
            if (lock::enabled()) drawToggle(g, x + w - 58, y + 6, s.lockOnLid, kAccentSet, false);
            else g.text("Needs a lock", x + w - 18, vy, 0.46f, fade(kInkSoft, 0.5f), Align::Right);
            break;
        case BatteryRow: drawToggle(g, x + w - 58, y + 6, s.batteryReminder, kAccentSet, false); break;
        case BackupRow:
            g.text(backups_ <= 0 ? "None yet" : (std::to_string(backups_) + " saved").c_str(), x + w - 18, vy, 0.46f,
                   kInkSoft, Align::Right);
            break;
        case AdvancedRow:
        case About: g.text(">", x + w - 18, vy, 0.46f, kInkSoft, Align::Right); break;
        default: break;
        }
    });
}

// ============================================================ AdvancedScene

namespace {
constexpr float kRowX = 8, kRowY = 38, kRowW = 304, kRowH = 44;
constexpr float kRow2Y = 180;   // handwriting samples
}

void AdvancedScene::toggleEncryption(App& app)
{
    if (!settings().encryptData) {
        if (!lock::enabled()) {
            app.toast("Set a lock in Password lock first");
            return;
        }
        app.push(std::make_unique<DialogScene>("Encrypt your data?",
            "Tasks, contacts, notes, events, countdowns, habits and voice memos will be encrypted with your lock. "
            "Forget your PIN, pattern or password and they can't be recovered by anyone.",
            "Encrypt", "Cancel", [](App& a, bool ok) {
                if (!ok) return;
                withVerify(a, "Encrypt my data", [](App& a2, const std::string& secret) {
                    bool done = false;
                    a2.runBusy("Encrypting your data",
                               [&](const Progress& p) { done = lock::setEncryption(true, secret, p); });
                    if (done) { sound::play(Sfx::Success); a2.toast("Your data is now encrypted"); }
                    else a2.toast("Couldn't encrypt. Nothing was changed.");
                });
            }, true));
        return;
    }
    withVerify(app, "Turn off encryption", [](App& a, const std::string& secret) {
        bool done = false;
        a.runBusy("Decrypting your data", [&](const Progress& p) { done = lock::setEncryption(false, secret, p); });
        if (done) a.toast("Encryption is off");
        else a.toast("Couldn't decrypt. Nothing was changed.");
    });
}

void AdvancedScene::update(App& app, const Input& in, float)
{
    const bool backTap = back_.update(in);
    held_ = in.holdingIn(kRowX, kRowY, kRowW, kRowH) ? 0 : in.holdingIn(kRowX, kRow2Y, kRowW, kRowH) ? 1 : -1;
    if (in.pressed(KEY_A) || in.tappedIn(kRowX, kRowY, kRowW, kRowH)) {
        toggleEncryption(app);
        return;
    }
    if (in.tappedIn(kRowX, kRow2Y, kRowW, kRowH)) {
        sound::play(Sfx::Open);
        app.push(std::make_unique<InkRecorderScene>());
        return;
    }
    if ((in.pressed(KEY_B) || backTap)) {
        sound::play(Sfx::Close);
        app.pop();
    }
}

void AdvancedScene::drawTop(Gfx& g)
{
    g.setDepth(depth::kPanel);
    drawPanel(g, 20, 30, 360, 196);
    g.setDepth(depth::kContent);
    drawIcon(g, IconId::Lock, 50, 58, 30, kDanger, ui(hex(0xF8FAFC)));   // the panel behind it
    g.text("Data encryption", 76, 44, 0.75f, kInk);
    g.textWrapped(
        "Encrypts your tasks, contacts, notes, scribbles, events, countdowns, habits, voice memos and learned "
        "words on the SD card (AES-256), "
        "using a key made from your PIN, pattern or password.\n\n"
        "If you forget it, the data is gone for good. There is no reset.\n\n"
        "It keeps your SD card private from casual snooping. A short PIN can still be guessed "
        "by someone with a computer and time: use a long PIN if that matters to you.\n\n"
        "Passwords and 2FA Codes always have their own password; this adds a second layer.",
        36, 80, 0.42f, kInkSoft, 330);
}

void AdvancedScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    g.text("Advanced", kBackRight + 6, 9, 0.55f, kInk);
    const bool on = settings().encryptData;
    g.roundRect(kRowX, kRowY, kRowW, kRowH, 10, held_ == 0 ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xE8)));
    g.text("Encrypt my data", kRowX + 14, kRowY + 6, 0.55f, kInk);
    g.text(on ? "On" : (lock::enabled() ? "Off" : "Off: needs a lock first"), kRowX + 14, kRowY + 24, 0.42f,
           on ? kAccentDeep : kInkSoft);
    drawToggle(g, kRowX + kRowW - 54, kRowY + 11, on, kDanger, false);   // the row is the stop
    g.textWrapped("Read the warning on the top screen before turning this on.", 20, 92, 0.45f, kInkSoft, 280);
    g.textWrapped("Not encrypted: settings, alarms, timers, world clocks and exported contacts.vcf files.",
                  20, 128, 0.42f, kInkSoft, 280);
    focus::add(kRowX, kRowY, kRowW, kRowH);
    focus::add(kRowX, kRow2Y, kRowW, kRowH);
    g.roundRect(kRowX, kRow2Y, kRowW, kRowH, 10, held_ == 1 ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xE8)));
    g.text("Record handwriting samples", kRowX + 14, kRow2Y + 6, 0.55f, kInk);
    g.text("Write prompted words, saved to the SD card", kRowX + 14, kRow2Y + 24, 0.42f, kInkSoft);
    g.text(">", kRowX + kRowW - 18, kRow2Y + 13, 0.46f, kInkSoft, Align::Right);
}
