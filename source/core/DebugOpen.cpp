#include "core/DebugOpen.hpp"

#ifdef FOLIO_AUTOOPEN
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "apps/AppRegistry.hpp"
#include "apps/ContactsScene.hpp"
#include "apps/CodesScene.hpp"
#include "apps/GeneratorScene.hpp"
#include "apps/PasswordsScene.hpp"
#include "apps/VaultFile.hpp"
#include "apps/VaultMath.hpp"
#include "apps/VaultStore.hpp"
#include "core/AppVault.hpp"
#include "apps/BeamScene.hpp"
#include "core/Json.hpp"
#include "apps/StressData.hpp"
#include "apps/CreditsScene.hpp"
#include "apps/DataStores.hpp"
#include "apps/ExpenseStore.hpp"
#include "apps/JournalStore.hpp"
#include "apps/Services.hpp"
#include "apps/JournalScene.hpp"
#include "apps/ListsScene.hpp"
#include "apps/SettingsScene.hpp"
#include "apps/InkRecorderScene.hpp"
#include "apps/FindScene.hpp"
#include "apps/NightstandScene.hpp"
#include "apps/ScribbleScene.hpp"
#include "apps/AlarmEditScene.hpp"
#include "games/MinesScene.hpp"
#include "games/SudokuScene.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "core/Sound.hpp"
#include "scenes/LockScene.hpp"
#include "core/Crypto.hpp"
#include "core/Backup.hpp"
#include "core/Clipboard.hpp"
#include "core/PrivateStore.hpp"
#include "core/Settings.hpp"
#include "core/Storage.hpp"
#include "core/Volume.hpp"
#include "core/Clock.hpp"
#include "core/Date.hpp"
#include "core/App.hpp"
#include "scenes/DialogScene.hpp"
#include "scenes/TextEditScene.hpp"

#include "games/BricksScene.hpp"
#include "games/GamesScene.hpp"
#include "games/SolitaireScene.hpp"
#include "qr/QrScannerScene.hpp"
#include "qr/QrShare.hpp"
#include "apps/ListStore.hpp"
#include "apps/MemoFormat.hpp"
#include "apps/MemoStore.hpp"
#include "apps/MemosScene.hpp"
#include "games/WordGuessScene.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

namespace {
// Every private-use character of the system font, to see which button
// symbols exist (debug only: AUTOOPEN=glyphs).
class GlyphsScene : public Scene {
public:
    GlyphsScene(int base) : base_(base) {}
    void update(App&, const Input&, float) override {}
    const char* title() const override { return "Glyphs"; }
    bool showsStatusBar() const override { return false; }
    void drawTop(Gfx& g) override { grid(g, base_, 400); }
    void drawBottom(Gfx& g) override { grid(g, base_ + 0x40, 320); }
private:
    void grid(Gfx& g, int from, float w)
    {
        g.rect(0, 0, w, 240, theme::hex(0xFFFFFF));
        const int cols = w > 350 ? 10 : 8;
        for (int i = 0; i < 0x40; i++) {
            const int cp = from + i;
            char s[8];
            s[0] = (char)(0xE0 | (cp >> 12)); s[1] = (char)(0x80 | ((cp >> 6) & 0x3F)); s[2] = (char)(0x80 | (cp & 0x3F)); s[3] = 0;
            char lab[8];
            snprintf(lab, sizeof lab, "%02X", cp & 0xFF);
            const float x = 4 + (i % cols) * (w / cols), y = 4 + (i / cols) * 34;
            g.text(lab, x, y + 18, 0.35f, theme::hex(0x888888));
            g.text(s, x + 2, y, 0.7f, theme::hex(0x000000));
        }
    }
    int base_;
};

// In-memory sample data for screenshots (only saved if the scene edits it).
void seedDemoData()
{
    const int today = date::today();
    if (todos::all().empty()) {
        const struct { const char* t; int p; int due; bool done; } tasks[] = {
            {"Renew library books", 2, date::addDays(today, -1), false},
            {"Call the dentist", 1, today, false},
            {"Water the plants", 3, today, false},
            {"Pick up dry cleaning", 3, today, true},
            {"Plan weekend hike", 4, date::addDays(today, 3), false},
            {"Learn to juggle", 5, 0, false},
        };
        for (auto& x : tasks) {
            Task t; t.id = todos::newId(); t.title = x.t; t.priority = x.p; t.due = x.due; t.done = x.done;
            if (x.done) t.doneOn = today;
            todos::all().push_back(t);
        }
        todos::all()[1].notes = "Ask about moving the cleaning to a Saturday morning.";
    }
    if (contacts::all().empty()) {
        const struct { const char* f; const char* l; const char* co; const char* m; const char* e; int b; } people[] = {
            {"Ada", "Lovelace", "Analytical Engines", "555-0142", "ada@example.com", 18151210},
            {"Grace", "Hopper", "", "555-0199", "grace@example.com", 19061209},
            {"Alan", "Turing", "", "555-0123", "", 19120623},
            {"Katherine", "Johnson", "NASA", "555-0167", "kj@example.com", 0},
            {"", "", "Pizza Planet", "555-0100", "", 0},
            {"Linus", "Pauling", "", "", "linus@example.com", 0},
        };
        for (auto& x : people) {
            Contact c; c.id = contacts::newId(); c.first = x.f; c.last = x.l; c.company = x.co;
            c.mobile = x.m; c.email = x.e; c.birthday = x.b;
            contacts::all().push_back(c);
        }
        contacts::all()[0].address = "12 St James's Square\nLondon";
        contacts::all()[0].notes = "First programmer. Ask about the Bernoulli numbers.";
        contacts::sort();
    }
    if (events::all().empty()) {
        const struct { const char* t; int day; bool allDay; int start, end, repeat, color; } evs[] = {
            {"Team standup", 0, false, 9 * 60 + 30, 9 * 60 + 45, events::Weekly, 3},
            {"Lunch with Sam", 0, false, 12 * 60 + 30, 13 * 60 + 30, events::None, 2},
            {"Yoga", 1, false, 18 * 60, 19 * 60, events::Weekly, 4},
            {"Dentist", 2, false, 10 * 60, 11 * 60, events::None, 0},
            {"Holiday party", 5, false, 19 * 60, 23 * 60, events::None, 1},
            {"Winter break", 9, true, 0, 0, events::None, 5},
        };
        for (auto& x : evs) {
            Event e; e.id = events::newId(); e.title = x.t; e.date = date::addDays(today, x.day);
            e.allDay = x.allDay; e.start = x.start; e.end = x.end; e.repeat = x.repeat; e.color = x.color;
            events::all().push_back(e);
        }
    }
    if (notes::all().empty()) {
        const long long now = (long long)rtc::nowMs();
        const struct { const char* b; int cat; bool pin; long long ago; } ns[] = {
            {"Groceries\nEggs, oat milk, basil, lemons, the good bread, coffee beans", 1, true, 0},
            {"Gift ideas\nMom: herb garden kit\nSam: puzzle box\nAlex: the board game from the cafe", 1, false, 3600000LL * 5},
            {"Q1 planning\nShip the beta by March. Hire one more designer. Move standup to 9:30.", 2, false, 86400000LL * 2},
            {"App idea\nA PDA for the 3DS with a Palm-style launcher and stereoscopic clock.", 3, false, 86400000LL * 6},
        };
        for (auto& x : ns) {
            Note n; n.id = notes::newId(); n.body = x.b; n.category = x.cat; n.pinned = x.pin; n.modified = now - x.ago;
            notes::all().push_back(n);
        }
        notes::sort();
    }
    if (countdowns::all().empty()) {
        const struct { const char* t; int date; bool yearly; bool hasTime; int time; int color; } cds[] = {
            {"Vacation in Lisbon", date::addDays(today, 23), false, true, 7 * 60 + 30, 6},
            {"Mom's birthday", date::addDays(date::addMonths(today, -12 * 58), 4), true, false, 0, 0},
            {"Concert", date::addDays(today, 1), false, true, 20 * 60, 7},
            {"Quit smoking", date::addDays(today, -120), false, false, 0, 4},
            {"Wedding anniversary", date::addDays(date::addMonths(today, -12 * 6), 140), true, false, 0, 1},
        };
        for (auto& x : cds) {
            Countdown c; c.id = countdowns::newId(); c.title = x.t; c.date = x.date; c.yearly = x.yearly;
            c.hasTime = x.hasTime; c.time = x.time; c.color = x.color;
            countdowns::all().push_back(c);
        }
    }
    if (habits::all().empty()) {
        const long t = date::diffDays(19700101, today);
        const struct { const char* n; int perWeek; int color; int every; int streak; } hs[] = {
            {"Read 20 pages", 0, 0, 1, 12}, {"Run", 3, 1, 2, 0}, {"Floss", 0, 4, 1, 3}, {"Call a friend", 1, 3, 6, 0},
        };
        for (auto& x : hs) {
            Habit h; h.id = habits::newId(); h.name = x.n; h.perWeek = x.perWeek; h.color = x.color;
            h.created = date::addDays(today, -70);
            for (long d = t - 70; d < t - x.streak; d++)
                if ((d * 7 + x.color) % 10 < 7 && d % x.every == 0) h.days.push_back(d);
            for (long d = t - x.streak; d < t; d++) h.days.push_back(d);
            habits::all().push_back(h);
        }
    }
}

// More for the home screen's summary (launcher only, so the apps' own demo
// data stays as it was): an alarm, a budget, a journal streak with today
// still unwritten, and with "/focus" a focus session under way. In memory
// only, like the rest.
void seedGlanceDemo()
{
    const int today = date::today();
    if (services::alarms().empty()) {
        Alarm a;
        a.id = services::newAlarmId();
        a.hour = 6; a.minute = 45; a.days = 0x3E; a.label = "Wake up";
        services::alarms().push_back(a);
    }
    expenses::seedDemo(today);
    if (journal::all().empty()) {
        for (int ago = 1; ago <= 4; ago++) {
            JournalEntry e;
            e.date = date::addDays(today, -ago);
            e.mood = 4;
            e.text = "A good day.";
            journal::all().push_back(e);
        }
    }
    if (debugFlag("/focus")) {
        services::pomodoro().reset(services::pomodoroConfig());
        services::pomodoro().done = 1;
        services::pomodoro().start((s64)rtc::nowMs() - 7 * 60000);
    }
}
} // namespace

namespace {
// Crypto checks that need mbedtls (only available in the 3DS build).
std::string cryptoSelfTest()
{
    int pass = 0, total = 0;
    std::string failed;
    auto check = [&](bool ok, const char* name) { total++; if (ok) pass++; else failed += std::string(" ") + name; };

    // RFC 7914 section 11: PBKDF2-HMAC-SHA256("passwd", "salt", 1, 64)
    const std::string salt = "salt";
    auto dk = crypto::pbkdf2("passwd", std::vector<uint8_t>(salt.begin(), salt.end()), 1, 64);
    check(crypto::toHex(dk) == "55ac046e56e3089fec1691c22544b605f94185216dde0465e68b9d57c20dacbc"
                               "49ca9cccf179b645991664b39d77ef317c71b845b1e30bd509112041d3a19783", "pbkdf2");
    check(crypto::fromHex(crypto::toHex(dk)) == dk, "hex");

    auto key = crypto::randomBytes(32);
    check(key != crypto::randomBytes(32), "random");
    auto sealed = crypto::seal(key, "hello, pocket world");
    std::string out;
    check(crypto::open(key, sealed.data(), sealed.size(), out) && out == "hello, pocket world", "roundtrip");
    sealed[sealed.size() - 1] ^= 1;
    check(!crypto::open(key, sealed.data(), sealed.size(), out), "tamper");
    auto other = crypto::randomBytes(32);
    sealed[sealed.size() - 1] ^= 1;
    check(!crypto::open(other, sealed.data(), sealed.size(), out), "wrongkey");

    // Private store: encrypted write, read back, then locked without the key.
    const bool wasOn = settings().encryptData;
    settings().encryptData = true;
    crypto::setDataKey(key);
    check(secure::write("selftest.bin", "{\"secret\": 42}"), "write");
    check(secure::isEncryptedFile("selftest.bin"), "isenc");
    check(secure::read("selftest.bin", out) == secure::Read::Ok && out == "{\"secret\": 42}", "read");
    crypto::clearDataKey();
    check(secure::read("selftest.bin", out) == secure::Read::Locked, "locked");
    check(!secure::write("selftest.bin", "plain"), "refuse");
    settings().encryptData = wasOn;
    storage::removeFile(storage::path("selftest.bin"));

    // 2FA: RFC 6238 appendix B vectors through mbedtls HMAC (8 digits).
    {
        auto acct = [](const char* seed, otp::Algo algo) {
            otp::Account a;
            a.secret = otp::base32Encode(std::vector<uint8_t>(seed, seed + strlen(seed)));
            a.algo = algo;
            a.digits = 8;
            a.period = 30;
            return a;
        };
        const otp::Account s1 = acct("12345678901234567890", otp::Algo::SHA1);
        const otp::Account s256 = acct("12345678901234567890123456789012", otp::Algo::SHA256);
        const otp::Account s512 = acct("1234567890123456789012345678901234567890123456789012345678901234",
                                       otp::Algo::SHA512);
        uint32_t c = 0;
        check(vault::code(s1, 59, c) && c == 94287082u, "totp-sha1");
        check(vault::code(s1, 1111111109, c) && c == 7081804u, "totp-sha1b");
        check(vault::code(s256, 59, c) && c == 46119246u, "totp-sha256");
        check(vault::code(s512, 59, c) && c == 90693936u, "totp-sha512");
        check(vault::code(s512, 20000000000LL, c) && c == 47863826u, "totp-2603");
    }
    // App vault inner layer through mbedtls: round trip, wrong key, tamper.
    {
        vaultfile::Header h;
        h.salt = crypto::randomBytes(vaultfile::kSaltLen);
        h.iterations = vaultfile::kMinIterations;
        std::string plainOut;
        vaultfile::Key k;
        const std::string sealedV =
            vaultfile::seal(AppVault::crypto(), crypto::pbkdf2("selftest password", h.salt, (int)h.iterations, 32), h,
                            "{\"logins\":[]}");
        check(vaultfile::unlock(AppVault::crypto(), "selftest password", sealedV, plainOut, k) == vaultfile::Open::Ok &&
                  plainOut == "{\"logins\":[]}", "vault-roundtrip");
        check(vaultfile::unlock(AppVault::crypto(), "selftest passworD", sealedV, plainOut, k) ==
                  vaultfile::Open::WrongKey, "vault-wrongpw");
        std::string t = sealedV;
        t[t.size() - 3] ^= 4;
        check(vaultfile::unlock(AppVault::crypto(), "selftest password", t, plainOut, k) == vaultfile::Open::WrongKey,
              "vault-tamper");
    }

    // Freed memory is zeroed (core/SecureMem.hpp): operator delete and jansson,
    // on newlib's allocator. (Peeking at freed blocks: newlib keeps its list
    // links at the start and a size word at the end, so only the middle is checked.)
    {
        auto middleClean = [](const volatile char* p, int from, int to) {
            for (int i = from; i < to; i++) if (p[i]) return false;
            return true;
        };
        char* p = new char[64];
        for (int i = 0; i < 64; i++) ((volatile char*)p)[i] = 'S';   // (not a dead store to drop)
        delete[] p;
        check(middleClean(p, 8, 56), "wipe-delete");
        json_t* j = json_string("SSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSS");
        const char* v = json_string_value(j);
        json_decref(j);
        check(middleClean(v, 8, 56), "wipe-json");
    }
    // What zeroing costs: 4 MB freed in 64 KB blocks.
    u64 wipeUs = 0;
    {
        std::vector<char*> blocks;
        for (int i = 0; i < 64; i++) { blocks.push_back(new char[65536]); memset(blocks.back(), 1, 65536); }
        const u64 w0 = svcGetSystemTick();
        for (char* b : blocks) delete[] b;
        wipeUs = (svcGetSystemTick() - w0) / (SYSCLOCK_ARM11 / 1000000);
    }

    const u64 t0 = osGetTime();
    crypto::pbkdf2("123456", crypto::randomBytes(16), settings().lockIterations, 32);
    const u64 ms = osGetTime() - t0;
    const u64 t1 = osGetTime();
    crypto::pbkdf2("selftest password", crypto::randomBytes(16), (int)vaultfile::kIterations, 32);
    const u64 msVault = osGetTime() - t1;

    char buf[240];
    snprintf(buf, sizeof buf, "%d/%d passed%s%s\nPBKDF2 x%d: %llu ms\nApp vault x%d: %llu ms\nFreeing 4 MB (zeroed): %llu ms",
             pass, total, failed.empty() ? "" : "\nFailed:", failed.c_str(), settings().lockIterations,
             (unsigned long long)ms, (int)vaultfile::kIterations, (unsigned long long)msVault,
             (unsigned long long)(wipeUs / 1000));
    return buf;
}
// Voice: three memos with real (speech-like) audio, written to the card; the
// list stays in memory. Two are new recordings (compressed in the background
// within seconds of opening Voice), one is "old" (not compressed).
void seedVoiceDemo()
{
    struct Spec { const char* name; float seconds; bool pack; int hoursAgo; };
    const Spec specs[] = {{"Grocery list", 25, true, 1}, {"Meeting notes", 70, false, 26}, {"Idea for the garden", 12, true, 75}};
    memos::all().clear();
    for (const Spec& sp : specs) {
        MemoClip clip;
        const uint32_t n = (uint32_t)(sp.seconds * memofmt::kRateHz);
        clip.reserve(n);
        std::vector<int16_t> block(memofmt::kChunkSamples);
        std::vector<uint8_t> bars;
        int bucket = 0, peak = 0;
        double ph = 0, y1 = 0, y2 = 0;
        for (uint32_t at = 0; at < n;) {
            const uint32_t k = std::min<uint32_t>(n - at, memofmt::kChunkSamples);
            for (uint32_t i = 0; i < k; i++) {
                const double t = (at + i) / (double)memofmt::kRateHz;
                ph += (130 + 40 * sin(t * 2.3)) / memofmt::kRateHz;
                const double src = ph >= 1 ? 1.0 : 0.0;
                if (ph >= 1) ph -= 1;
                const double r = 0.97, f = 700 + 300 * sin(t * 3.1);
                const double y = src + 2 * r * cos(2 * M_PI * f / memofmt::kRateHz) * y1 - r * r * y2;
                y2 = y1;
                y1 = y;
                const double env = (0.5 + 0.5 * sin(t * 2 * M_PI * 3.5)) * (fmod(t, 4.0) < 3.2 ? 1 : 0);
                const int v = (int)std::max(-32000.0, std::min(32000.0, y * 900 * env));
                block[i] = (int16_t)v;
                peak = std::max(peak, abs(v));
                if (++bucket == (int)memofmt::kPeakBucket) { bars.push_back(memofmt::peakByte(peak)); clip.notePeak(peak); peak = bucket = 0; }
            }
            clip.append(block.data(), k);
            at += k;
        }
        Memo m;
        m.id = memos::newId();
        m.name = sp.name;
        m.created = (long long)rtc::nowMs() - sp.hoursAgo * 3600000LL;
        m.samples = clip.samples();
        m.wave = memofmt::resample(bars, memofmt::kOverviewBars);
        m.pack = sp.pack;
        if (memos::writeAudio(m.id, clip)) memos::all().push_back(m);
    }
}
} // namespace

void debugAutoOpen(App& app)
{
    if (debugFlag("/stress")) {   // a heavy user's data, in memory only: nothing is written while it runs
        storage::setReadOnly(true);
        stress::generate(false);
    }
    if (debugDemo()) seedDemoData();
    if (debugFlag("/dark")) settings().theme = 1;
    if (debugFlag("/dayfirst")) settings().dayFirst = true;   // not saved
    // The volume warnings ("/mute" reads the slider as zero, see core/Volume):
    // an alarm that's on, and with "/volumetoast" the toast, held up.
    if (debugFlag("/mute") && services::alarms().empty()) {
        Alarm a;
        a.id = services::newAlarmId();
        a.hour = 6; a.minute = 45; a.days = 0x3E; a.label = "Wake up";
        services::alarms().push_back(a);
    }
    if (debugFlag("/volumetoast")) volume::warnIfSilent(app, volume::What::Alarm);
    if (debugFlag("/mycard") && !contacts::all().empty()) settings().myCard = contacts::all()[0].id;   // "My card" (not saved)
    const char* name = FOLIO_AUTOOPEN;
    // "app/extra" opens the app; scenes may read the extra via debugExtra().
    char base[32];
    strncpy(base, name, sizeof base - 1);
    base[sizeof base - 1] = 0;
    if (char* slash = strchr(base, '/')) *slash = 0;
    if (base[0] == 0 && debugDemo()) seedGlanceDemo();

    if (strcmp(base, "glyphs") == 0) {
        app.push(std::make_unique<GlyphsScene>(0xE000));
        return;
    }
    if (strcmp(base, "glyphs2") == 0) {
        app.push(std::make_unique<GlyphsScene>(0xE070));
        return;
    }
    if (strcmp(base, "nightstand") == 0) {
        app.push(std::make_unique<NightstandScene>());
        return;
    }
    if (strcmp(base, "about") == 0) {   // Settings with About Folio selected
        auto s = std::make_unique<SettingsScene>();
        s->selectAbout();
        app.push(std::move(s));
        return;
    }
    if (strcmp(base, "advanced") == 0) { app.push(std::make_unique<AdvancedScene>()); return; }
    if (strcmp(base, "credits") == 0) {
        auto c = std::make_unique<CreditsScene>();
        if (debugFlag("/last")) c->selectLast();
        if (debugFlag("/opus")) c->selectNamed("Opus");
        app.push(std::move(c));
        return;
    }
    if (strcmp(base, "samples") == 0) { app.push(std::make_unique<InkRecorderScene>()); return; }
    if (strcmp(base, "hand") == 0) {   // handwriting pad; "/ink" seeds writing, "/hold" keeps it unread
        settings().inputMethod = 1;      // not saved
        app.push(std::make_unique<TextEditScene>("New note", "Groceries:\n", TextEditScene::MultiLine, 2000, nullptr));
        return;
    }
    if (strcmp(base, "editor") == 0 && (debugFlag("/typing") || debugFlag("/typo"))) {   // keyboard suggestions
        app.push(std::make_unique<TextEditScene>(
            "New note", debugFlag("/typo") ? "Dinner with my freind" : "Pick up groceries and call the dent",
            TextEditScene::MultiLine, 2000, nullptr));
        return;
    }
    if (strcmp(base, "editor") == 0) {
        auto ed = std::make_unique<TextEditScene>(
            "New note", "Shopping list for Saturday. Remember to pick up the dry cleaning before noon,\nand call about the dentist appointment.",
            TextEditScene::MultiLine, 2000, nullptr);
        if (debugFlag("/select")) ed->startSelecting(40, 76);   // "pick up the dry cleaning before noon"
        if (debugFlag("/clip")) clipboard::set("Pick up the dry cleaning");
        app.push(std::move(ed));
        if (debugFlag("/menu")) {   // the Edit menu as it looks with something to paste
            app.push(std::make_unique<ActionSheetScene>("Edit", std::vector<std::string>{"Select...", "Select word", "Select all", "Paste", "Undo"},
                                                        [](App&, int) {}));
        }
        if (debugFlag("/shake"))
            app.push(std::make_unique<DialogScene>("Undo typing?", "Shaking the console takes back what you typed last.",
                                                   "Undo", "Cancel", [](App&, bool) {}));
        return;
    }
    if (debugFlag("/clip")) clipboard::set("correct-horse-battery", true);
    if (strcmp(base, "pin") == 0 || strcmp(base, "pattern") == 0 || strcmp(base, "password") == 0) {
        const lock::Type t = base[1] == 'i' ? lock::Pin : strcmp(base, "password") == 0 ? lock::Password : lock::Pattern;
        app.push(std::make_unique<LockScene>(debugFlag("/setup") ? LockScene::Setup : LockScene::Unlock, t));
        return;
    }
    // Passwords / 2FA Codes / generator. With /demo: FAKE sample data in
    // memory, never saved. /warning, /setup, /unlock show those screens.
    if (strcmp(base, "generator") == 0) {
        if (debugFlag("/phrase")) settings().genMode = 1;   // not saved (demo)
        app.push(std::make_unique<GeneratorScene>());
        return;
    }
    if (strcmp(base, "codes") == 0) {
        auto codes = std::make_unique<CodesScene>();
        if (debugFlag("/scanned"))   // as if the QR Scanner handed over a FAKE setup code
            codes->requestScanned("otpauth://totp/Example%20Mail:alex%40example.com?secret=JBSWY3DPEHPK3PXP&issuer=Example%20Mail");
        app.push(std::move(codes));
        return;
    }
    if (strcmp(base, "selftest") == 0) {
        app.push(std::make_unique<DialogScene>("Crypto self-test", cryptoSelfTest(), "OK", "Close", nullptr, false));
        return;
    }
    if (strcmp(base, "backuptest") == 0) {
        std::string before;
        storage::readText(storage::path("todos.json"), before);
        int made = 0, restored = 0;
        const std::string name = backup::create(&made);
        const bool ok = !name.empty() && backup::restore(name, &restored);
        std::string after;
        storage::readText(storage::path("todos.json"), after);
        char msg[200];
        snprintf(msg, sizeof msg, "made %s (%d files)\nrestore %s (%d files)\nbackups listed: %d\ntodos.json identical: %s",
                 name.c_str(), made, ok ? "ok" : "FAILED", restored, (int)backup::list().size(),
                 before == after ? "yes" : "NO");
        app.push(std::make_unique<DialogScene>("Backup test", msg, "OK", "Close", nullptr, false));
        return;
    }
    if (strcmp(base, "find") == 0) {
        app.push(std::make_unique<FindScene>());
        return;
    }
    if ((strcmp(base, "notes") == 0 || strcmp(base, "transfer") == 0) && debugFlag("/scribble")) {   // a pinned scribble (notes preview, web page)
        ScribbleScene seed(-1, true);
        seed.debugSeed();
        Note n;
        n.id = 9999;
        n.scribble = true;
        n.pinned = true;
        n.body = "Doodle";
        n.modified = (long long)rtc::nowMs();
        notes::all().insert(notes::all().begin(), n);
        secure::write(datastores::scribbleFile(n.id), ScribbleScene::encode(seed.strokes(), ScribbleScene::Paper));
    }
    if (strcmp(base, "scribble") == 0) {
        auto sc = std::make_unique<ScribbleScene>(-1, true);   // id -1: never saved
        sc->debugSeed();
        app.push(std::move(sc));
        return;
    }
    if (strcmp(base, "glyphs") == 0) {
        app.push(std::make_unique<GlyphsScene>(0xE000));
        return;
    }
    if (strcmp(base, "glyphs2") == 0) {
        app.push(std::make_unique<GlyphsScene>(0xE070));
        return;
    }
    if (strcmp(base, "nightstand") == 0) {
        app.push(std::make_unique<NightstandScene>());
        return;
    }
    if (strcmp(base, "advanced") == 0) {
        app.push(std::make_unique<AdvancedScene>());
        return;
    }
    // Games: "games/demo" (the hub with each game's summary of a sample state),
    // "sudoku" (/demo: a game under way with pencil marks; /write:
    // Write mode with an unread 7 on the grid), "mines" (/demo: a field with flags).
    if (strcmp(base, "sudoku") == 0) { app.push(std::make_unique<SudokuScene>()); return; }
    if (strcmp(base, "mines") == 0) { app.push(std::make_unique<MinesScene>()); return; }
    if (strcmp(base, "tones") == 0) {   // a Settings option list, current one ticked
        std::vector<std::string> names;
        for (int k = 0; k < sound::toneCount(); k++) names.push_back(sound::toneName(k));
        app.push(std::make_unique<SettingsScene>());
        app.push(std::make_unique<ActionSheetScene>("Timer sound", names, 2, nullptr));
        return;
    }
    if (strcmp(base, "alarmedit") == 0) {
        Alarm a;
        a.hour = 6; a.minute = 45;
        app.push(std::make_unique<AlarmEditScene>(a, true));
        return;
    }
    if (strcmp(base, "dialog") == 0) {
        app.push(std::make_unique<DialogScene>("Delete this note?", "It will be removed from your SD card. This can't be undone.",
                                               "Delete", "Cancel", nullptr, true));
        return;
    }
    if (strcmp(base, "beam") == 0) {   // "/sheet", "/manysheet", "/pick", "/picknotes", "/udssend", "/sendmany", "/code", "/wait", "/accept", "/acceptmany", "/ir", "/palm"
        beamui::debugOpen(app);
        return;
    }
    if (strcmp(base, "transfer") == 0 && debugDemo()) {   // sample lists, journal and expenses for the web pages
        { ListsScene seedLists; }
        { JournalScene seedJournal; }
        expenses::seedDemo(date::today());
    }
    if (strcmp(base, "transfer") == 0 && debugFlag("/memo")) {   // a 65-second tone as a voice memo (the WAV download)
        MemoClip clip;
        const uint32_t n = (uint32_t)(65 * memofmt::kRateHz);
        clip.reserve(n);
        std::vector<int16_t> block(memofmt::kChunkSamples);
        for (uint32_t at = 0; at < n;) {
            const uint32_t k = std::min<uint32_t>(n - at, memofmt::kChunkSamples);
            for (uint32_t i = 0; i < k; i++) block[i] = (int16_t)(8000 * sinf(2 * 3.14159265f * 440 * (at + i) / memofmt::kRateHz));
            clip.append(block.data(), k);
            at += k;
        }
        Memo m;
        m.id = memos::newId();
        m.name = "Test tone: 440 Hz";
        m.created = (long long)rtc::nowMs();
        m.samples = clip.samples();
        if (memos::writeAudio(m.id, clip)) memos::all().insert(memos::all().begin(), m);   // in memory: the list isn't saved
    }
    // QR Scanner: qr/fake/<url|vcard|mecard|event|wifi|otp|text> (a made-up
    // camera, Azahar's left alone; /hold keeps scanning, /timing shows decode
    // times). qrshow/<contact|event|note|list|todo|wifi|link|long|secret>.
    if (strcmp(base, "qr") == 0) {
        auto* q = new QrScannerScene();
        app.push(std::unique_ptr<QrScannerScene>(q));
        if (debugFlag("/help")) q->help(app);
        return;
    }
    if (strcmp(base, "qrshow") == 0) {
        qrshare::ShareItem it;
        if (debugFlag("/contact")) {
            Contact c;
            c.first = "Sam"; c.last = "Rivera"; c.company = "Example Co"; c.mobile = "+1 555 0100";
            c.email = "sam@example.com"; c.address = "12 Elm St\nSpringfield 12345"; c.birthday = date::pack(1990, 4, 12);
            c.notes = "Met at the book club";
            it = qrshare::fromContact(c);
        } else if (debugFlag("/event")) {
            Event e;
            e.title = "Team lunch"; e.date = date::addDays(date::today(), 1); e.start = 12 * 60; e.end = 13 * 60 + 30;
            e.notes = "Noodle Bar. Bring the gift card.";
            it = qrshare::fromEvent(e);
        } else if (debugFlag("/note")) {
            Note n;
            n.body = "Book club\nNext month: The Left Hand of Darkness. Bring snacks; Dana hosts.";
            it = qrshare::fromNote(n);
        } else if (debugFlag("/list")) {
            CheckList l;
            l.name = "Groceries";
            const char* items[] = {"Milk", "Eggs", "Bread", "Apples", "Coffee"};
            int id = 1;
            for (const char* t : items) { listmath::Item x; x.id = id++; x.text = t; x.done = id == 3; l.items.push_back(x); }
            it = qrshare::fromList(l);
        } else if (debugFlag("/todo")) {
            Task t;
            t.title = "Renew the library card"; t.due = date::addDays(date::today(), 3); t.notes = "Bring proof of address";
            it = qrshare::fromTask(t);
        } else if (debugFlag("/wifi")) {
            it.kind = "Wi-Fi network"; it.title = "Home Network";
            it.text = "WIFI:T:WPA;S:Home Network;P:correct horse battery;;";
        } else if (debugFlag("/long")) {   // too long even for version 23 at L: the refusal
            it.kind = "Text"; it.title = "Long"; it.text = std::string(1500, 'x');
        } else if (debugFlag("/secret")) {
            it.kind = "2FA account (for an authenticator app)"; it.title = "Example Mail (alex@example.com)";
            it.text = "otpauth://totp/Example%20Mail:alex%40example.com?secret=JBSWY3DPEHPK3PXP&issuer=Example%20Mail";
            it.secret = true;
        } else {
            it.kind = "Link"; it.title = "https://example.com/folio"; it.text = "https://example.com/folio";
        }
        qrshare::show(app, std::move(it));
        return;
    }
    if (strcmp(base, "contacts") == 0 && debugFlag("/menu")) {   // the Y menu (This is me, Share my card)
        auto c = std::make_unique<ContactsScene>();
        ContactsScene* raw = c.get();
        app.push(std::move(c));
        raw->menu(app);
        return;
    }
    // Voice/memos: sample memos (see seedVoiceDemo); "/ask" Compress old
    // memos, "/menu" the Options sheet, "/play" plays the newest from the middle.
    if (strcmp(base, "Voice") == 0 && debugFlag("/memos")) {
        seedVoiceDemo();
        auto v = std::make_unique<MemosScene>();
        MemosScene* raw = v.get();
        app.push(std::move(v));
        if (debugFlag("/ask")) raw->debugCompressDialog(app);
        else if (debugFlag("/menu")) raw->debugOptions(app);
        else if (debugFlag("/play")) raw->debugPlay(app);
        return;
    }
    // Bricks: bricks/demo (mid-level, frozen), bricks/auto (plays itself),
    // bricks/pause, bricks/scores. The debug screens never save.
    if (strcmp(base, "bricks") == 0) {
        auto b = std::make_unique<BricksScene>();
        if (debugFlag("/demo")) b->debugDemo();
        else if (debugFlag("/auto")) b->debugAuto();
        else if (debugFlag("/pause")) b->debugPause();
        else if (debugFlag("/scores")) b->debugScores();
        app.push(std::move(b));
        return;
    }
    // Word guess: "/demo" three guesses in, "/stats", "/write" (handwriting pad with ink).
    if (strcmp(base, "wordguess") == 0) {
        app.push(std::make_unique<WordGuessScene>());
        return;
    }
    // Games: "solitaire" (with /demo a game part way through, /won its end).
    if (strcmp(base, "solitaire") == 0) {
        app.push(std::make_unique<GamesScene>());
        app.push(std::make_unique<SolitaireScene>());
        return;
    }
    int i = apps::find(base);
    if (i >= 0) app.push(apps::create(i));
}

bool debugDemo()
{
    const std::string name = FOLIO_AUTOOPEN;
    return name.find("/demo") != std::string::npos;
}

bool debugFlag(const char* flag)
{
    return std::string(FOLIO_AUTOOPEN).find(flag) != std::string::npos;
}
#else
bool debugFlag(const char*) { return false; }
void debugAutoOpen(App&) {}
bool debugDemo() { return false; }
#endif
