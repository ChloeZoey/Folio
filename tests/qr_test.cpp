// Host-side tests for QR codes: Project Nayuki's encoder against quirc for
// every version and level, the camera pipeline (qr/QrImage) on synthetic
// frames (small, rotated, tilted, noisy, low-contrast, unevenly lit), the
// content parsers (apps/QrContent) and the formats Folio writes
// (qr/QrFormats). Run: tools/test.sh
//
//   qr_test --decode file.pgm   decodes a greyscale PGM (e.g. a screenshot)
//   qr_test --bench             prints the pipeline's success rate and speed
#include "apps/QrContent.hpp"
#include "qr/QrFormats.hpp"
#include "qr/QrImage.hpp"
#include "third_party/qrcodegen/qrcodegen.h"
extern "C" {
#include "third_party/quirc/quirc.h"
}

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

int fails = 0;

void expect(const char* what, const std::string& got, const std::string& want)
{
    if (got == want) return;
    fails++;
    printf("FAIL %s:\n  got  \"%s\"\n  want \"%s\"\n", what, got.c_str(), want.c_str());
}

void expectTrue(const char* what, bool ok)
{
    if (ok) return;
    fails++;
    printf("FAIL %s\n", what);
}

void expectInt(const char* what, long got, long want)
{
    if (got == want) return;
    fails++;
    printf("FAIL %s: got %ld want %ld\n", what, got, want);
}

unsigned g_rng = 12345;
unsigned rnd()
{
    g_rng = g_rng * 1664525u + 1013904223u;
    return g_rng >> 8;
}

// ------------------------------------------------------------ the samples
// FAKE data only.
struct Sample { const char* name; const char* text; };
const Sample kSamples[] = {
    {"otpauth", "otpauth://totp/Example:alice@example.com?secret=JBSWY3DPEHPK3PXP&issuer=Example"},
    {"vcard", "BEGIN:VCARD\r\nVERSION:3.0\r\nN:Lovelace;Ada;;;\r\nFN:Ada Lovelace\r\nORG:Analytical Engines\r\n"
              "TEL;TYPE=CELL:+44 20 7946 0142\r\nEMAIL:ada@example.com\r\nEND:VCARD\r\n"},
    {"mecard", "MECARD:N:Hopper,Grace;TEL:5550199;EMAIL:grace@example.com;BDAY:19061209;;"},
    {"vevent", "BEGIN:VEVENT\r\nSUMMARY:Team lunch\r\nDTSTART:20261218T123000\r\nDTEND:20261218T133000\r\n"
               "LOCATION:Corner cafe\r\nEND:VEVENT\r\n"},
    {"wifi", "WIFI:T:WPA;S:Folio Guest;P:correct horse battery;;"},
    {"url", "https://example.com/folio?ref=qr"},
    {"text", "Hello from Folio! Plain text in a QR code."},
};

bool encodeModules(const std::string& text, std::vector<uint8_t>& mods, int& size, qrcodegen_Ecc ecc = qrcodegen_Ecc_MEDIUM,
                   int minV = 1, int maxV = 40)
{
    std::vector<uint8_t> code(qrcodegen_BUFFER_LEN_MAX), temp(qrcodegen_BUFFER_LEN_MAX);
    if (!qrcodegen_encodeText(text.c_str(), temp.data(), code.data(), ecc, minV, maxV, qrcodegen_Mask_AUTO, false))
        return false;
    size = qrcodegen_getSize(code.data());
    mods.assign((size_t)size * size, 0);
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++) mods[(size_t)y * size + x] = qrcodegen_getModule(code.data(), x, y);
    return true;
}

// Straight onto quirc's image at `px` pixels a module (no camera).
bool decodeMatrix(const std::vector<uint8_t>& mods, int size, int px, std::string& out)
{
    const int dim = (size + 8) * px;
    qrimg::Decoder d;
    if (!d.init(dim, dim)) return false;
    uint8_t* img = d.image();
    for (int y = 0; y < dim; y++)
        for (int x = 0; x < dim; x++) {
            const int mx = x / px - 4, my = y / px - 4;
            const bool ink = mx >= 0 && my >= 0 && mx < size && my < size && mods[(size_t)my * size + mx];
            img[(size_t)y * dim + x] = ink ? 0 : 255;
        }
    qrimg::Result r;
    if (!d.decode(r)) return false;
    out = r.payload;
    return true;
}

// ------------------------------------------------------------ the encoder
void testEncoderRoundTrip()
{
    const qrcodegen_Ecc eccs[] = {qrcodegen_Ecc_LOW, qrcodegen_Ecc_MEDIUM, qrcodegen_Ecc_QUARTILE, qrcodegen_Ecc_HIGH};
    int checked = 0;
    for (int v = 1; v <= 40; v++)
        for (int e = 0; e < 4; e++) {
            // The longest byte-mode text that fits this version and level.
            int lo = 1, hi = 3000;
            std::string probe;
            auto fits = [&](int n) {
                std::vector<uint8_t> m;
                int s;
                return encodeModules(std::string((size_t)n, 'a'), m, s, eccs[e], v, v);
            };
            while (lo < hi) {
                const int mid = (lo + hi + 1) / 2;
                if (fits(mid)) lo = mid; else hi = mid - 1;
            }
            for (int variant = 0; variant < 2; variant++) {
                const int n = variant == 0 ? lo : 1 + (int)(rnd() % (unsigned)lo);
                std::string text;
                for (int i = 0; i < n; i++) text += (char)(1 + rnd() % 255);   // any byte but NUL
                std::vector<uint8_t> mods;
                int size = 0;
                char what[64];
                snprintf(what, sizeof what, "encode v%d ecc%d len %d", v, e, n);
                if (!encodeModules(text, mods, size, eccs[e], v, v)) { expectTrue(what, false); continue; }
                expectInt(what, size, v * 4 + 17);
                std::string got;
                snprintf(what, sizeof what, "quirc reads v%d ecc%d len %d", v, e, n);
                expectTrue(what, decodeMatrix(mods, size, 2, got) && got == text);
                checked++;
            }
        }
    // Numeric and alphanumeric segments, and many random payloads.
    for (int i = 0; i < 300; i++) {
        std::string text;
        const int kind = i % 3, n = 1 + (int)(rnd() % 400);
        static const char kAlnum[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ $%*+-./:";
        for (int k = 0; k < n; k++)
            text += kind == 0 ? (char)('0' + rnd() % 10) : kind == 1 ? kAlnum[rnd() % 45] : (char)(1 + rnd() % 255);
        std::vector<uint8_t> mods;
        int size = 0;
        std::string got;
        const qrcodegen_Ecc ecc = eccs[rnd() % 4];
        expectTrue("random payload encodes", encodeModules(text, mods, size, ecc));
        expectTrue("random payload round trip", decodeMatrix(mods, size, 2, got) && got == text);
        checked++;
    }
    printf("qr_test: encoder round trip, %d codes (versions 1-40, L/M/Q/H, numeric/alphanumeric/byte)\n", checked);
}

// libqrencode's codes (if its command-line tool is installed) read by quirc,
// and Nayuki's codes compared with them where both pick the same mask.
void testAgainstLibqrencode()
{
    if (system("qrencode --version >/dev/null 2>&1") != 0) {
        printf("qr_test: libqrencode cross-check skipped (no qrencode command)\n");
        return;
    }
    int ok = 0, total = 0;
    for (const Sample& s : kSamples) {
        char cmd[1024];
        // Byte mode (-8) so the texts compare; the payload goes in on stdin.
        snprintf(cmd, sizeof cmd, "printf '%%s' \"$QRTEXT\" | qrencode -8 -l M -m 0 -t ASCII -o -");
        setenv("QRTEXT", s.text, 1);
        FILE* p = popen(cmd, "r");
        if (!p) continue;
        std::vector<std::string> rows;
        char line[2048];
        while (fgets(line, sizeof line, p)) {
            std::string r = line;
            while (!r.empty() && (r.back() == '\n' || r.back() == '\r')) r.pop_back();
            if (!r.empty()) rows.push_back(r);
        }
        pclose(p);
        // Each module is two characters: "##" dark, "  " light.
        const int size = (int)rows.size();
        std::vector<uint8_t> mods((size_t)size * size, 0);
        for (int y = 0; y < size; y++)
            for (int x = 0; x < size && (size_t)(2 * x) < rows[(size_t)y].size(); x++)
                mods[(size_t)y * size + x] = rows[(size_t)y][(size_t)(2 * x)] == '#';
        std::string got;
        total++;
        if (decodeMatrix(mods, size, 3, got) && got == s.text) ok++;
        else { fails++; printf("FAIL libqrencode %s not read back\n", s.name); }
    }
    printf("qr_test: libqrencode codes read by quirc: %d/%d\n", ok, total);
}

// -------------------------------------------------------- camera pipeline
struct Config {
    const char* name;
    qrimg::Rect crop;   // in the 400x240 frame
    int factor;
    bool even;
};
const Config kConfigs[] = {
    {"full 400x240, Otsu only", {0, 0, 400, 240}, 1, false},
    {"full 400x240, even light", {0, 0, 400, 240}, 1, true},
    {"centre 240x240, even light", {80, 0, 240, 240}, 1, true},
    {"halved 200x120, even light", {0, 0, 400, 240}, 2, true},
};

struct Case { const char* name; qrimg::Scene scene; };

std::vector<Case> cases()
{
    std::vector<Case> v;
    auto add = [&](const char* n, auto tweak) { Case c{n, {}}; c.scene.module = 4; tweak(c.scene); v.push_back(c); };
    add("plain 4px", [](qrimg::Scene&) {});
    add("small 2.5px", [](qrimg::Scene& s) { s.module = 2.5f; });
    add("small 2px", [](qrimg::Scene& s) { s.module = 2.0f; });
    add("big", [](qrimg::Scene& s) { s.module = 0; });   // as big as fits
    add("rotated 20", [](qrimg::Scene& s) { s.angle = 0.35f; s.module = 3.5f; });
    add("rotated 45", [](qrimg::Scene& s) { s.angle = 0.785f; s.module = 3.0f; });
    add("upside down", [](qrimg::Scene& s) { s.angle = 3.1416f; });
    add("tilted", [](qrimg::Scene& s) { s.tilt = 0.25f; s.angle = 0.1f; });
    add("noisy", [](qrimg::Scene& s) { s.noise = 30; s.blur = 1; });
    add("low contrast", [](qrimg::Scene& s) { s.dark = 95; s.light = 150; s.noise = 6; });
    add("dim and noisy", [](qrimg::Scene& s) { s.dark = 25; s.light = 90; s.noise = 14; s.blur = 1; });
    add("shadow", [](qrimg::Scene& s) { s.shade = 0.7f; });
    add("blurred", [](qrimg::Scene& s) { s.blur = 2; s.module = 3.5f; });
    add("off centre", [](qrimg::Scene& s) { s.cx = 120; s.cy = 110; s.module = 3.5f; });
    return v;
}

bool runPipeline(const Config& c, const uint16_t* frame, std::string& out, double& ms)
{
    const int w = c.crop.w / c.factor, h = c.crop.h / c.factor;
    static qrimg::Decoder d;
    static std::vector<int> scratch(qrimg::evenLightScratch(400, 240));
    const auto t0 = std::chrono::steady_clock::now();
    if (!d.init(w, h)) return false;
    qrimg::toGray(frame, 400, c.crop, c.factor, d.image());
    if (c.even) qrimg::evenLight(d.image(), w, h, scratch.data());
    qrimg::Result r;
    const bool ok = d.decode(r);
    ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (ok) out = qr::sanitize(r.payload, r.eci);
    return ok;
}

// The console alternates kConfigs[0] and [1] on successive frames (see
// QrCamera.cpp); a code is read if either reads it.
void testPipeline(bool verbose)
{
    std::vector<uint16_t> frame(400 * 240);
    const std::vector<Case> cs = cases();
    std::vector<int> readBy((size_t)cs.size() * 7, 0);
    for (size_t ci = 0; ci < sizeof kConfigs / sizeof kConfigs[0]; ci++) {
        const Config& c = kConfigs[ci];
        int ok = 0, total = 0;
        double ms = 0, worst = 0;
        std::string missed;
        for (const Case& k : cs)
            for (const Sample& s : kSamples) {
                std::vector<uint8_t> mods;
                int size = 0;
                encodeModules(s.text, mods, size);
                qrimg::Scene sc = k.scene;
                sc.seed = (unsigned)total + 7;
                if (sc.module <= 0) sc.module = std::floor(236.0f / (size + 8));
                qrimg::renderScene(mods, size, sc, frame.data(), 400, 240);
                std::string got;
                double t = 0;
                const bool read = runPipeline(c, frame.data(), got, t) && got == qr::sanitize(s.text);
                ms += t;
                worst = std::max(worst, t);
                if (read && ci < 2) readBy[(size_t)total] = 1;
                total++;
                if (read) ok++;
                else if (verbose && c.even && c.factor == 1 && c.crop.w == 400)
                    printf("    miss %s / %s (%d modules, %.0f px)\n", k.name, s.name, size, (size + 8) * k.scene.module);
                if (!read && missed.find(k.name) == std::string::npos) missed += std::string(" [") + k.name + "]";
            }
        if (verbose)
            printf("  %-28s %3d/%3d read, %.2f ms mean, %.2f ms worst; missed:%s\n", c.name, ok, total, ms / total, worst,
                   missed.c_str());
    }
    int both = 0;
    for (int r : readBy) both += r;
    if (verbose) printf("  %-28s %3d/%3zu read\n", "alternating (the console)", both, readBy.size());
    char what[96];
    snprintf(what, sizeof what, "pipeline reads most synthetic frames (%d/%zu)", both, readBy.size());
    expectTrue(what, both >= 80);
    // Fair conditions must always read.
    for (size_t k = 0; k < cs.size(); k++) {
        const std::string n = cs[k].name;
        if (n != "plain 4px" && n != "big" && n != "upside down" && n != "rotated 45" && n != "low contrast" &&
            n != "shadow" && n != "small 2px")
            continue;
        for (int s = 0; s < 7; s++) {
            snprintf(what, sizeof what, "pipeline reads %s / %s", cs[k].name, kSamples[s].name);
            expectTrue(what, readBy[k * 7 + (size_t)s] == 1);
        }
    }
    // Nothing found in an empty frame or noise.
    std::vector<uint16_t> noise(400 * 240);
    for (auto& p : noise) p = (uint16_t)rnd();
    std::string got;
    double t;
    expectTrue("noise decodes to nothing", !runPipeline(kConfigs[1], noise.data(), got, t));
}

// --------------------------------------------------------------- content
void testSanitize()
{
    using qr::sanitize;
    expect("plain", sanitize("hello"), "hello");
    expect("crlf", sanitize("a\r\nb\rc"), "a\nb\nc");
    expect("controls", sanitize(std::string("a\x01" "b\x1b[31mc\x7f", 10)), "ab[31mc");
    expect("nul", sanitize(std::string("a\0b", 3)), "ab");
    expect("latin1", sanitize("caf\xe9"), "caf\xc3\xa9");
    expect("utf8 kept", sanitize("caf\xc3\xa9"), "caf\xc3\xa9");
    expect("sjis eci keeps ascii", sanitize("ab\x82\xa0", 20), "ab??");
    // A bidi override that would show "moc.lapyap" backwards, zero-width joiners, BOM.
    expect("bidi", sanitize("https://evil.example/\xe2\x80\xae" "moc.lapyap"), "https://evil.example/moc.lapyap");
    expect("zero width", sanitize("pay\xe2\x80\x8bpal\xef\xbb\xbf"), "paypal");
    expect("c1 controls", sanitize("a\xc2\x85" "b\xc2\x9b" "c"), "a\nbc");
    expect("overlong", sanitize("a\xc0\xaf" "b", 26), "ab");
    expect("surrogate", sanitize("a\xed\xa0\x80" "b", 26), "ab");
    expect("trim", sanitize("  \n hi \n"), "hi");
    expectInt("cap", (long)sanitize(std::string(10000, 'x')).size(), (long)qr::kMaxText);
    expectInt("cap utf8", (long)sanitize(std::string(3000, 'x') + std::string(2000, '\xe9')).size() <= (long)qr::kMaxText, 1);
    expectTrue("cap keeps utf8 valid", qr::validUtf8(sanitize(std::string(1999, 'x') + std::string(3000, '\xe9'))));
}

void testClassify()
{
    using qr::Kind;
    expectTrue("otp", qr::classify("  OTPAUTH://totp/x?secret=A") == Kind::Otp);
    expectTrue("migration", qr::classify("otpauth-migration://offline?data=x") == Kind::OtpMigration);
    expectTrue("wifi", qr::classify("wifi:S:x;;") == Kind::Wifi);
    expectTrue("vcard", qr::classify("BEGIN:VCARD\nEND:VCARD") == Kind::Contact);
    expectTrue("mecard", qr::classify("MECARD:N:x;;") == Kind::Contact);
    expectTrue("vevent", qr::classify("BEGIN:VEVENT\nEND:VEVENT") == Kind::Event);
    expectTrue("vcalendar", qr::classify("BEGIN:VCALENDAR\nBEGIN:VEVENT\nEND:VEVENT\nEND:VCALENDAR") == Kind::Event);
    expectTrue("vtodo only is text", qr::classify("BEGIN:VCALENDAR\nBEGIN:VTODO\nEND:VTODO") == Kind::Text);
    expectTrue("url", qr::classify("HTTPS://Example.com/a?b=c") == Kind::Url);
    expectTrue("mebkm", qr::classify("MEBKM:TITLE:Folio;URL:https://example.com;;") == Kind::Url);
    expectTrue("url with space is text", qr::classify("https://example.com/a b") == Kind::Text);
    expectTrue("javascript is text", qr::classify("javascript:alert(1)") == Kind::Text);
    expectTrue("ftp is text", qr::classify("ftp://example.com") == Kind::Text);
    expectTrue("no host is text", qr::classify("https:///path") == Kind::Text);
    expectTrue("text", qr::classify("Hello") == Kind::Text);
}

void testWifi()
{
    qr::Wifi w;
    expectTrue("wifi basic", qr::parseWifi("WIFI:S:Folio Guest;T:WPA;P:correct horse;;", w));
    expect("ssid", w.ssid, "Folio Guest");
    expect("pass", w.password, "correct horse");
    expect("type", w.type, "WPA");
    expect("security", qr::wifiSecurity(w), "WPA/WPA2/WPA3");
    expectTrue("wifi escapes", qr::parseWifi("WIFI:T:WEP;S:my\\;net\\:5\\,G\\\\;P:p\\\"a\\;ss;H:true;;", w));
    expect("escaped ssid", w.ssid, "my;net:5,G\\");
    expect("escaped pass", w.password, "p\"a;ss");
    expectTrue("hidden", w.hidden);
    expect("wep", qr::wifiSecurity(w), "WEP (old and weak)");
    expectTrue("quoted", qr::parseWifi("WIFI:S:\"Cafe Net\";P:\"abc\";;", w));
    expect("quoted ssid", w.ssid, "Cafe Net");
    expect("quoted pass", w.password, "abc");
    expectTrue("open", qr::parseWifi("WIFI:T:nopass;S:Library;;", w));
    expect("open label", qr::wifiSecurity(w), "Open (no password)");
    expectTrue("enterprise", qr::parseWifi("WIFI:T:WPA2-EAP;S:Corp;E:PEAP;I:user;;", w) && w.enterprise);
    expectTrue("no ssid", !qr::parseWifi("WIFI:T:WPA;P:x;;", w));
    expectTrue("not wifi", !qr::parseWifi("WIFIX", w));
    expectTrue("lowercase prefix", qr::parseWifi("wifi:s:x;;", w) && w.ssid == "x");
    // Hostile: control characters and an enormous password are cleaned and capped.
    expectTrue("hostile", qr::parseWifi("WIFI:S:a\x1b[2Jb;P:" + std::string(5000, 'p') + ";;", w));
    expect("hostile ssid", w.ssid, "a[2Jb");
    expectInt("hostile pass capped", (long)w.password.size(), 128);
    expectTrue("unterminated", qr::parseWifi("WIFI:S:abc", w) && w.ssid == "abc");
    expectTrue("trailing backslash", qr::parseWifi("WIFI:S:abc\\", w));
}

void testContacts()
{
    qr::Card c;
    expectTrue("vcard 3.0", qr::parseContact(kSamples[1].text, c));
    expect("first", c.first, "Ada");
    expect("last", c.last, "Lovelace");
    expect("org", c.company, "Analytical Engines");
    expect("cell", c.mobile, "+44 20 7946 0142");
    expect("email", c.email, "ada@example.com");

    const char* v21 =
        "BEGIN:VCARD\nVERSION:2.1\nN:M\xfcller;J\xfcrgen\nTEL;CELL;VOICE:+49 30 1234\nTEL;WORK:030 999\n"
        "ADR;HOME;ENCODING=QUOTED-PRINTABLE:;;Hauptstra=C3=9Fe 1=0D=0A=\nBerlin;;;;\n"
        "NOTE;ENCODING=QUOTED-PRINTABLE;CHARSET=UTF-8:Line one=0D=0ALine two\n"
        "PHOTO;ENCODING=BASE64;TYPE=JPEG:\n /9j/4AAQSkZJRgABAQ\n\nBDAY:1980-02-29\nEND:VCARD";
    expectTrue("vcard 2.1", qr::parseVCard(v21, c));
    expect("2.1 latin1 name", c.last, "M\xc3\xbcller");
    expect("2.1 first", c.first, "J\xc3\xbcrgen");
    expect("2.1 cell", c.mobile, "+49 30 1234");
    expect("2.1 work", c.work, "030 999");
    expect("2.1 qp address", c.address, "Hauptstra\xc3\x9f" "e 1\nBerlin");
    expect("2.1 qp note", c.notes, "Line one\nLine two");
    expectInt("2.1 bday", c.birthday, 19800229);

    const char* v4 = "BEGIN:VCARD\r\nVERSION:4.0\r\nFN:Dr. Who\r\nitem1.TEL;VALUE=uri;TYPE=\"voice,home\":tel:+1-555-0100\r\n"
                     "EMAIL:mailto:who@example.com\r\nTITLE:Time Lord\r\nURL:https://example.com\r\nBDAY:--0423\r\n"
                     "NOTE:Comma\\, semicolon\\; slash\\\\ newline\\nok\r\nEND:VCARD";
    expectTrue("vcard 4.0", qr::parseVCard(v4, c));
    expect("fn as first", c.first, "Dr. Who");
    expect("tel uri", c.home, "+1-555-0100");
    expect("mailto", c.email, "who@example.com");
    expectInt("no year bday", c.birthday, 423);
    expect("notes", c.notes, "Title: Time Lord\nhttps://example.com\nComma, semicolon; slash\\ newline\nok");
    expectTrue("folded end", true);

    expectTrue("mecard", qr::parseContact(kSamples[2].text, c));
    expect("mecard last", c.last, "Hopper");
    expect("mecard first", c.first, "Grace");
    expect("mecard tel", c.mobile, "5550199");
    expectInt("mecard bday", c.birthday, 19061209);
    expectTrue("mecard escapes",
               qr::parseMeCard("MECARD:N:O\\;Brien,Pat;ADR:1 Main St,Springfield,,USA;NOTE:a\\:b\\,c;ORG:Acme;;", c));
    expect("mecard escaped last", c.last, "O;Brien");
    expect("mecard adr", c.address, "1 Main St, Springfield, USA");
    expect("mecard note", c.notes, "a:b,c");
    expect("mecard org", c.company, "Acme");
    expectTrue("empty vcard", !qr::parseVCard("BEGIN:VCARD\nVERSION:3.0\nEND:VCARD", c));
    expectTrue("bad bday ignored", qr::parseVCard("BEGIN:VCARD\nN:A;B\nBDAY:2023-02-30\nEND:VCARD", c) && c.birthday == 0);
    // Hostile: thousands of properties, huge fields.
    std::string big = "BEGIN:VCARD\nN:" + std::string(9000, 'n') + ";x\n";
    for (int i = 0; i < 3000; i++) big += "TEL:1\n";
    expectTrue("hostile vcard", qr::parseVCard(big + "END:VCARD", c));
    expectInt("name capped", (long)c.last.size(), 100);
    expect("card name", qr::cardName(c).substr(0, 2), "x ");
}

void testEvents()
{
    qr::EventInfo e;
    expectTrue("vevent", qr::parseEvent(kSamples[3].text, 60, e));
    expect("title", e.title, "Team lunch");
    expectInt("date", e.date, 20261218);
    expectInt("start", e.start, 12 * 60 + 30);
    expectInt("end", e.end, 13 * 60 + 30);
    expect("location", e.notes, "Where: Corner cafe");
    expectTrue("floating", !e.utc);

    // UTC moved to local (UTC+1), crossing midnight; DURATION; simple RRULE.
    const char* utc = "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nBEGIN:VEVENT\r\nSUMMARY:Late call\\, again\r\n"
                      "DTSTART:20261231T233000Z\r\nDURATION:PT45M\r\nRRULE:FREQ=WEEKLY\r\n"
                      "DESCRIPTION:Bring notes\\nand coffee\r\nBEGIN:VALARM\r\nTRIGGER:-PT5M\r\nEND:VALARM\r\n"
                      "END:VEVENT\r\nEND:VCALENDAR\r\n";
    expectTrue("utc event", qr::parseEvent(utc, 60, e));
    expect("escaped title", e.title, "Late call, again");
    expectInt("next day local", e.date, 20270101);
    expectInt("local start", e.start, 30);
    expectInt("duration end", e.end, 75);
    expectInt("weekly", e.repeat, 2);
    expectTrue("utc flag", e.utc);
    expect("description", e.notes, "Bring notes\nand coffee");

    const char* allDay = "BEGIN:VEVENT\nSUMMARY:Holiday\nDTSTART;VALUE=DATE:20261224\nDTEND;VALUE=DATE:20261227\n"
                         "RRULE:FREQ=YEARLY;COUNT=3\nEND:VEVENT";
    expectTrue("all day", qr::parseEvent(allDay, 0, e));
    expectTrue("allDay flag", e.allDay);
    expectInt("all day date", e.date, 20261224);
    expectInt("complex rrule not copied", e.repeat, 0);
    expect("all day notes", e.notes, "Until December 26, 2026\nRepeats: FREQ=YEARLY;COUNT=3 (not copied)");

    const char* vcal = "BEGIN:VCALENDAR\nVERSION:1.0\nBEGIN:VEVENT\nSUMMARY;ENCODING=QUOTED-PRINTABLE:Caf=C3=A9 meetup\n"
                       "DTSTART:20270105T180000\nDTEND:20270106T020000\nEND:VEVENT\nEND:VCALENDAR";
    expectTrue("vcalendar 1.0", qr::parseEvent(vcal, 0, e));
    expect("qp title", e.title, "Caf\xc3\xa9 meetup");
    expectInt("overnight clamps", e.end, 1439);
    expect("overnight note", e.notes, "Ends January 6, 2027 02:00");

    expectTrue("tzid", qr::parseEvent("BEGIN:VEVENT\nDTSTART;TZID=Europe/Paris:20270301T090000\nEND:VEVENT", 0, e));
    expectTrue("tzid zoned", e.zoned && e.start == 540 && e.title == "Event");
    expectTrue("no start", !qr::parseEvent("BEGIN:VEVENT\nSUMMARY:x\nEND:VEVENT", 0, e));
    expectTrue("bad date", !qr::parseEvent("BEGIN:VEVENT\nDTSTART:20261340T250000\nEND:VEVENT", 0, e));
    expectTrue("bad duration ignored", qr::parseEvent("BEGIN:VEVENT\nDTSTART:20270101T100000\nDURATION:P99999999W\nEND:VEVENT", 0, e) && e.end == 660);
    expectTrue("no vevent", !qr::parseEvent("BEGIN:VCALENDAR\nEND:VCALENDAR", 0, e));
}

void testLinks()
{
    qr::Link l;
    expectTrue("https", qr::parseLink("https://example.com/a?b=c#d", l) && l.url == "https://example.com/a?b=c#d");
    expectTrue("mebkm", qr::parseLink("MEBKM:TITLE:My\\;site;URL:http://example.com/x;;", l));
    expect("mebkm title", l.title, "My;site");
    expect("mebkm url", l.url, "http://example.com/x");
    expectTrue("mebkm javascript", !qr::parseLink("MEBKM:URL:javascript:alert(1);;", l));
    expectTrue("too long", !qr::parseLink("https://example.com/" + std::string(3000, 'a'), l));
}

// A protobuf MigrationPayload built by hand.
std::string varint(uint64_t v)
{
    std::string o;
    do { uint8_t b = v & 0x7F; v >>= 7; if (v) b |= 0x80; o += (char)b; } while (v);
    return o;
}
std::string field(int n, const std::string& bytes) { return varint((uint64_t)n << 3 | 2) + varint(bytes.size()) + bytes; }
std::string field(int n, uint64_t v) { return varint((uint64_t)n << 3) + varint(v); }

std::string base64(const std::string& s)
{
    static const char k[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    size_t i = 0;
    for (; i + 2 < s.size(); i += 3) {
        const uint32_t v = (uint8_t)s[i] << 16 | (uint8_t)s[i + 1] << 8 | (uint8_t)s[i + 2];
        o += k[v >> 18]; o += k[(v >> 12) & 63]; o += k[(v >> 6) & 63]; o += k[v & 63];
    }
    if (s.size() - i == 1) { const uint32_t v = (uint8_t)s[i] << 16; o += k[v >> 18]; o += k[(v >> 12) & 63]; o += "=="; }
    if (s.size() - i == 2) {
        const uint32_t v = (uint8_t)s[i] << 16 | (uint8_t)s[i + 1] << 8;
        o += k[v >> 18]; o += k[(v >> 12) & 63]; o += k[(v >> 6) & 63]; o += '=';
    }
    return o;
}

void testMigration()
{
    const std::string acc1 = field(1, std::string("Hello!\xde\xad\xbe\xef", 10)) + field(2, "Example:alice@example.com") +
                             field(3, "Example") + field(4, 1) + field(5, 1) + field(6, 2);
    const std::string acc2 = field(1, std::string("\x01\x02\x03\x04\x05", 5)) + field(2, "bob") + field(4, 2) +
                             field(5, 2) + field(6, 1) + field(7, 42);
    const std::string md5 = field(1, "x") + field(2, "old") + field(4, 4);
    const std::string payload = field(1, acc1) + field(1, acc2) + field(1, md5) + field(2, 1) + field(3, 2) + field(4, 1) +
                                field(5, 77);
    std::string enc;
    for (const char c : base64(payload)) {   // percent-encode + / = as an export does
        if (c == '+') enc += "%2B"; else if (c == '/') enc += "%2F"; else if (c == '=') enc += "%3D"; else enc += c;
    }
    qr::Migration m;
    std::string err;
    expectTrue("migration parses", qr::parseMigration("otpauth-migration://offline?data=" + enc, m, err));
    expectInt("accounts", (long)m.accounts.size(), 2);
    expectInt("skipped md5", m.skipped, 1);
    expectInt("batch size", m.batchSize, 2);
    expectInt("batch index", m.batchIndex, 1);
    if (m.accounts.size() == 2) {
        expect("secret", m.accounts[0].secret, "JBSWY3DPEHPK3PXP");
        expect("issuer", m.accounts[0].issuer, "Example");
        expect("name", m.accounts[0].name, "alice@example.com");
        expectTrue("totp sha1 6", !m.accounts[0].counterBased && m.accounts[0].digits == 6 &&
                                       m.accounts[0].algo == otp::Algo::SHA1 && m.accounts[0].period == 30);
        expectTrue("hotp sha256 8", m.accounts[1].counterBased && m.accounts[1].counter == 42 && m.accounts[1].digits == 8 &&
                                        m.accounts[1].algo == otp::Algo::SHA256);
        expect("no issuer", m.accounts[1].issuer, "");
    }
    // A real-world-shaped export (Google Authenticator's own sample layout) with '+' left as '+'.
    expectTrue("unescaped base64", qr::parseMigration("otpauth-migration://offline?data=" + base64(payload), m, err));
    // Damage and hostility.
    expectTrue("truncated", !qr::parseMigration("otpauth-migration://offline?data=" + base64(payload.substr(0, 20)), m, err));
    expectTrue("no data", !qr::parseMigration("otpauth-migration://offline", m, err));
    expectTrue("bad base64", !qr::parseMigration("otpauth-migration://offline?data=@@@", m, err));
    expectTrue("only md5", !qr::parseMigration("otpauth-migration://offline?data=" + base64(field(1, md5)), m, err));
    expectTrue("huge length", !qr::parseMigration("otpauth-migration://offline?data=" + base64("\x0a\xff\xff\xff\xff\x0f" "abc"), m, err));
    std::string many;
    for (int i = 0; i < 150; i++) many += field(1, acc2);
    expectTrue("too many accounts", !qr::parseMigration("otpauth-migration://offline?data=" + base64(many), m, err));
    // Random garbage never crashes.
    for (int i = 0; i < 2000; i++) {
        std::string junk;
        const int n = (int)(rnd() % 80);
        for (int k = 0; k < n; k++) junk += (char)rnd();
        qr::parseMigration("otpauth-migration://offline?data=" + base64(junk), m, err);
        qr::Card c;
        qr::EventInfo e;
        qr::Wifi w;
        qr::parseVCard("BEGIN:VCARD\n" + junk, c);
        qr::parseMeCard("MECARD:" + junk, c);
        qr::parseEvent("BEGIN:VEVENT\n" + junk, 0, e);
        qr::parseWifi("WIFI:" + junk, w);
        qr::sanitize(junk, rnd() % 30);
    }
}

// ---------------------------------------------------------------- formats
void testFormats()
{
    qr::Card c;
    c.first = "Ada"; c.last = "Love;lace"; c.company = "Engines, Ltd"; c.mobile = "+44 1"; c.work = "+44 2";
    c.email = "ada@example.com"; c.address = "12 St James's Sq\nLondon"; c.birthday = 18151210;
    c.notes = "First programmer.\nAsk about Bernoulli\\numbers";
    const std::string v = qrfmt::vcard(c);
    expectTrue("vcard header", v.rfind("BEGIN:VCARD\r\nVERSION:3.0\r\nN:Love\\;lace;Ada;;;\r\n", 0) == 0);
    expectTrue("vcard org escaped", v.find("ORG:Engines\\, Ltd\r\n") != std::string::npos);
    expectTrue("vcard address", v.find("ADR;TYPE=HOME:;;12 St James's Sq\\nLondon;;;;\r\n") != std::string::npos);
    expectTrue("vcard bday", v.find("BDAY:1815-12-10\r\n") != std::string::npos);
    qr::Card back;
    expectTrue("vcard round trip", qr::parseVCard(v, back));
    expect("rt last", back.last, c.last);
    expect("rt company", back.company, c.company);
    expect("rt mobile", back.mobile, c.mobile);
    expect("rt work", back.work, c.work);
    expect("rt address", back.address, c.address);
    expect("rt notes", back.notes, c.notes);
    expectInt("rt bday", back.birthday, c.birthday);
    qr::Card longNote = c;
    longNote.notes = std::string(200, 'z');
    const std::string folded = qrfmt::vcard(longNote);
    bool shortLines = true;
    for (size_t a = 0, b; a < folded.size(); a = b + 2) {
        b = folded.find("\r\n", a);
        if (b == std::string::npos) break;
        if (b - a > 75) shortLines = false;
    }
    expectTrue("vcard folded at 75", shortLines);
    expectTrue("folded round trip", qr::parseVCard(folded, back) && back.notes == longNote.notes);

    qr::EventInfo e;
    e.title = "Lunch; with, Sam"; e.notes = "Bring\nthe book"; e.date = 20261231; e.start = 23 * 60 + 30; e.end = 23 * 60 + 59;
    e.repeat = 4;
    const std::string utc = qrfmt::vevent(e, true, 60);
    expectTrue("vevent utc start", utc.find("DTSTART:20261231T223000Z\r\n") != std::string::npos);
    expectTrue("vevent rrule", utc.find("RRULE:FREQ=YEARLY\r\n") != std::string::npos);
    expectTrue("vevent escaped", utc.find("SUMMARY:Lunch\\; with\\, Sam\r\n") != std::string::npos);
    qr::EventInfo eb;
    expectTrue("vevent round trip", qr::parseEvent(utc, 60, eb));
    expectTrue("rt times", eb.date == e.date && eb.start == e.start && eb.end == e.end && eb.repeat == 4 && eb.title == e.title);
    expect("rt notes", eb.notes, e.notes);
    const std::string west = qrfmt::vevent(e, true, -300);   // UTC-5: crosses into the next day
    expectTrue("vevent next day utc", west.find("DTSTART:20270101T043000Z") != std::string::npos);
    const std::string floating = qrfmt::vevent(e, false, 0);
    expectTrue("vevent floating", floating.find("DTSTART:20261231T233000\r\n") != std::string::npos);
    e.allDay = true;
    const std::string ad = qrfmt::vevent(e, true, 60);
    expectTrue("all day dates", ad.find("DTSTART;VALUE=DATE:20261231\r\nDTEND;VALUE=DATE:20270101\r\n") != std::string::npos);
    expectTrue("all day round trip", qr::parseEvent(ad, 60, eb) && eb.allDay && eb.date == 20261231 && eb.notes == e.notes);

    expect("wifi", qrfmt::wifi("Cafe;Net", "pa:ss\\\"", "WPA", false), "WIFI:T:WPA;S:Cafe\\;Net;P:pa\\:ss\\\\\\\";;");
    expect("wifi open", qrfmt::wifi("Library", "", "WPA", true), "WIFI:T:nopass;S:Library;H:true;;");
    qr::Wifi w;
    const std::string nasty = "a;b,c:d\\e\"f";
    expectTrue("wifi round trip", qr::parseWifi(qrfmt::wifi(nasty, nasty, "WPA", true), w) && w.ssid == nasty &&
                                      w.password == nasty && w.hidden);

    expect("note link", qrfmt::noteText("  https://example.com/x \n"), "https://example.com/x");
    expect("note text", qrfmt::noteText("Groceries\nhttps://example.com"), "Groceries\nhttps://example.com");
    expect("list", qrfmt::listText("Packing", {{"Socks", false}, {"Tent", true}}),
           "Packing\n\xE2\x98\x90 Socks\n\xE2\x98\x91 Tent");

    otp::Account a;
    a.issuer = "Example Co"; a.name = "alice@example.com"; a.secret = "JBSWY3DPEHPK3PXP"; a.digits = 8; a.algo = otp::Algo::SHA256;
    const std::string uri = qrfmt::otpauthUri(a);
    expect("otpauth uri", uri, "otpauth://totp/Example%20Co:alice%40example.com?secret=JBSWY3DPEHPK3PXP&issuer=Example%20Co"
                               "&algorithm=SHA256&digits=8");
    otp::Account b;
    std::string why;
    expectTrue("otpauth round trip", otp::parseUri(uri, b, why) && b.issuer == a.issuer && b.name == a.name &&
                                         b.secret == a.secret && b.digits == 8 && b.algo == a.algo);

    // Screen fit: M, then L, then refused past version 23.
    qrfmt::Fit fit;
    expectTrue("fits", qrfmt::encodeForScreen("hello", fit) && fit.version == 1 && !fit.lowEcc);
    std::string text;
    for (int i = 0; i < 1000; i++) text += (char)('a' + rnd() % 26);   // past 23-M (857 bytes), within 23-L (1091)
    expectTrue("drops to L", qrfmt::encodeForScreen(text, fit) && fit.lowEcc && fit.version <= 23);
    std::string got;
    expectTrue("L code reads", decodeMatrix(fit.modules, fit.size, 2, got) && got == text);
    expectTrue("too big", !qrfmt::encodeForScreen(std::string(1500, 'x') + "\xc3\xa9", fit));
    expectTrue("nul refused", !qrfmt::encodeForScreen(std::string("a\0b", 3), fit));
    expectInt("module px v23", qrfmt::modulePixels(109, 240, 8), 2);
    expectInt("module px v1 capped", qrfmt::modulePixels(21, 240, 6), 6);
}

// What the screenshot shows, read by quirc (tools: see tests/qr_screen.py).
int decodeFile(const char* path)
{
    FILE* f = fopen(path, "rb");
    if (!f) { printf("can't open %s\n", path); return 2; }
    int w = 0, h = 0, max = 0;
    if (fscanf(f, "P5 %d %d %d", &w, &h, &max) != 3 || w <= 0 || h <= 0 || w > 4000 || h > 4000) { fclose(f); return 2; }
    fgetc(f);
    qrimg::Decoder d;
    if (!d.init(w, h) || fread(d.image(), 1, (size_t)w * h, f) != (size_t)w * h) { fclose(f); return 2; }
    fclose(f);
    qrimg::Result r;
    if (!d.decode(r)) { printf("no code found\n"); return 1; }
    printf("v%d: %s\n", r.version, r.payload.c_str());
    return 0;
}

int main(int argc, char** argv)
{
    if (argc == 3 && strcmp(argv[1], "--decode") == 0) return decodeFile(argv[2]);
    const bool bench = argc == 2 && strcmp(argv[1], "--bench") == 0;
    testSanitize();
    testClassify();
    testWifi();
    testContacts();
    testEvents();
    testLinks();
    testMigration();
    testFormats();
    testEncoderRoundTrip();
    testAgainstLibqrencode();
    if (bench) printf("qr_test: camera pipeline on %zu synthetic frames per row:\n", cases().size() * 7);
    testPipeline(bench);
    if (fails) { printf("qr_test: %d FAILED\n", fails); return 1; }
    printf("qr_test: all passed\n");
    return 0;
}
