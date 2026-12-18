#include "apps/QrContent.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

#include "apps/TransferMath.hpp"
#include "core/Date.hpp"

namespace qr {

namespace {
// Field caps (bytes).
constexpr size_t kName = 100, kPhone = 40, kEmail = 120, kAddress = 300, kNotes = 1500, kTitle = 200;
constexpr size_t kSsid = 64, kWifiPass = 128, kUrl = 2048;
constexpr size_t kMaxProps = 400;

std::string lower(std::string s)
{
    for (char& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

std::string upper(std::string s)
{
    for (char& c : s) c = (char)toupper((unsigned char)c);
    return s;
}

bool startsWithNoCase(const std::string& s, const char* prefix)
{
    const size_t n = strlen(prefix);
    if (s.size() < n) return false;
    for (size_t i = 0; i < n; i++)
        if (tolower((unsigned char)s[i]) != tolower((unsigned char)prefix[i])) return false;
    return true;
}

std::string trim(const std::string& s)
{
    size_t a = 0, b = s.size();
    while (a < b && isspace((unsigned char)s[a])) a++;
    while (b > a && isspace((unsigned char)s[b - 1])) b--;
    return s.substr(a, b - a);
}

std::string line(const std::string& s, size_t max) { return web::cleanText(s, max, false); }
std::string lines(const std::string& s, size_t max) { return web::cleanText(s, max, true); }

void appendNote(std::string& notes, const std::string& add)
{
    if (add.empty()) return;
    if (!notes.empty()) notes += '\n';
    notes += add;
    notes = lines(notes, kNotes);
}

// Length of a well-formed UTF-8 character at i, 0 if it isn't one.
size_t charLen(const std::string& s, size_t i, uint32_t* cpOut = nullptr)
{
    const unsigned char c = (unsigned char)s[i];
    size_t n;
    uint32_t cp;
    if (c < 0x80) { if (cpOut) *cpOut = c; return 1; }
    if ((c & 0xE0) == 0xC0) { n = 2; cp = c & 0x1F; }
    else if ((c & 0xF0) == 0xE0) { n = 3; cp = c & 0x0F; }
    else if ((c & 0xF8) == 0xF0) { n = 4; cp = c & 0x07; }
    else return 0;
    if (i + n > s.size()) return 0;
    for (size_t k = 1; k < n; k++) {
        const unsigned char d = (unsigned char)s[i + k];
        if ((d & 0xC0) != 0x80) return 0;
        cp = (cp << 6) | (d & 0x3F);
    }
    if ((n == 2 && cp < 0x80) || (n == 3 && cp < 0x800) || (n == 4 && cp < 0x10000)) return 0;
    if ((cp >= 0xD800 && cp <= 0xDFFF) || cp > 0x10FFFF) return 0;
    if (cpOut) *cpOut = cp;
    return n;
}

// Characters that change how text is shown without being seen: bidi
// overrides and isolates (which can make "moc.evil" read as "live.com"),
// zero-width spaces and joiners, and the byte-order mark.
bool invisible(uint32_t cp)
{
    return cp == 0x200B || cp == 0x200C || cp == 0x200D || cp == 0x200E || cp == 0x200F || cp == 0x2060 ||
           (cp >= 0x202A && cp <= 0x202E) || (cp >= 0x2066 && cp <= 0x2069) || cp == 0xFEFF ||
           (cp >= 0xFFF9 && cp <= 0xFFFB);
}

int hexVal(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// ------------------------------------------------- vCard / iCalendar lines
struct Prop {
    std::string name;     // uppercased, without a group ("item1.")
    std::string params;   // uppercased, ";TYPE=CELL;VOICE" (may be empty)
    std::string value;    // raw: escapes still in, quoted-printable decoded
};

bool hasParam(const Prop& p, const char* what) { return p.params.find(what) != std::string::npos; }

std::string decodeQuotedPrintable(const std::string& s)
{
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '=' && i + 2 < s.size() && hexVal(s[i + 1]) >= 0 && hexVal(s[i + 2]) >= 0) {
            o += (char)(hexVal(s[i + 1]) * 16 + hexVal(s[i + 2]));
            i += 2;
        } else {
            o += s[i];
        }
    }
    return o;
}

// Splits text into properties: folded lines (CRLF + space or tab) are
// joined, quoted-printable values (vCard 2.1, vCalendar 1.0) are decoded,
// with their soft line breaks, and so is a non-UTF-8 CHARSET.
std::vector<Prop> readProps(const std::string& text)
{
    std::vector<std::string> raw;
    size_t start = 0;
    while (start < text.size() && raw.size() < kMaxProps * 4) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string ln = text.substr(start, end - start);
        if (!ln.empty() && ln.back() == '\r') ln.pop_back();
        start = end + 1;
        if (!ln.empty() && (ln[0] == ' ' || ln[0] == '\t') && !raw.empty()) raw.back() += ln.substr(1);
        else raw.push_back(ln);
    }
    std::vector<Prop> out;
    for (size_t i = 0; i < raw.size() && out.size() < kMaxProps; i++) {
        std::string ln = raw[i];
        const size_t colon = ln.find(':');
        if (colon == std::string::npos || colon == 0) continue;
        Prop p;
        std::string key = ln.substr(0, colon);
        p.value = ln.substr(colon + 1);
        const size_t semi = key.find(';');
        p.name = upper(key.substr(0, semi));
        if (semi != std::string::npos) p.params = upper(key.substr(semi));
        const size_t dot = p.name.rfind('.');
        if (dot != std::string::npos) p.name = p.name.substr(dot + 1);
        if (hasParam(p, "QUOTED-PRINTABLE")) {
            // A trailing '=' is a soft line break: the value goes on.
            while (!p.value.empty() && p.value.back() == '=' && i + 1 < raw.size()) {
                p.value.pop_back();
                p.value += raw[++i];
            }
            p.value = decodeQuotedPrintable(p.value);
            if (!validUtf8(p.value)) p.value = latin1ToUtf8(p.value);
        } else if (!validUtf8(p.value)) {
            p.value = latin1ToUtf8(p.value);
        }
        out.push_back(std::move(p));
    }
    return out;
}

// vCard and iCalendar text escapes: \n \N \, \; \: \\ .
std::string unescape(const std::string& s)
{
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            const char n = s[++i];
            o += (n == 'n' || n == 'N') ? '\n' : n;
        } else {
            o += s[i];
        }
    }
    return o;
}

// Splits on unescaped `sep`, then unescapes each part.
std::vector<std::string> splitEscaped(const std::string& s, char sep, size_t maxParts = 16)
{
    std::vector<std::string> parts(1);
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '\\' && i + 1 < s.size()) { parts.back() += s[i]; parts.back() += s[++i]; }
        else if (s[i] == sep && parts.size() < maxParts) parts.emplace_back();
        else parts.back() += s[i];
    }
    for (auto& p : parts) p = unescape(p);
    return parts;
}

bool validDate(int y, int m, int d)
{
    if (m < 1 || m > 12 || d < 1) return false;
    if (y == 0) return d <= (m == 2 ? 29 : date::daysInMonth(2000, m));
    return y >= 1800 && y <= 2200 && d <= date::daysInMonth(y, m);
}

// "1906-12-09", "19061209", "--12-09", "--1209" (also with a time after it).
int parseBirthday(const std::string& v)
{
    const std::string s = trim(v);
    int y = 0, m = 0, d = 0;
    auto digits = [&](size_t from, size_t n, int& out) {
        if (from + n > s.size()) return false;
        out = 0;
        for (size_t k = 0; k < n; k++) {
            if (!isdigit((unsigned char)s[from + k])) return false;
            out = out * 10 + (s[from + k] - '0');
        }
        return true;
    };
    bool ok = false;
    if (s.size() >= 4 && s[0] == '-' && s[1] == '-') {
        ok = (digits(2, 2, m) && s.size() > 5 && s[4] == '-' && digits(5, 2, d)) || (digits(2, 2, m) && digits(4, 2, d));
    } else if (s.size() >= 10 && s[4] == '-' && s[7] == '-') {
        ok = digits(0, 4, y) && digits(5, 2, m) && digits(8, 2, d);
    } else if (s.size() >= 8) {
        ok = digits(0, 4, y) && digits(4, 2, m) && digits(6, 2, d);
    }
    if (!ok || !validDate(y, m, d)) return 0;
    return date::pack(y, m, d);
}

std::string phoneValue(const std::string& v)
{
    std::string s = trim(unescape(v));
    if (startsWithNoCase(s, "tel:")) s = s.substr(4);
    return line(s, kPhone);
}

void addPhone(Card& c, const std::string& number, const std::string& params)
{
    if (number.empty()) return;
    const std::string p = lower(params);
    if (p.find("cell") != std::string::npos || p.find("mobile") != std::string::npos) {
        if (c.mobile.empty()) { c.mobile = number; return; }
    } else if (p.find("work") != std::string::npos) {
        if (c.work.empty()) { c.work = number; return; }
    } else if (p.find("home") != std::string::npos) {
        if (c.home.empty()) { c.home = number; return; }
    }
    // Untyped, or the slot is taken: the first free one.
    if (c.mobile.empty()) c.mobile = number;
    else if (c.home.empty()) c.home = number;
    else if (c.work.empty()) c.work = number;
}
} // namespace

// ================================================================ cleaning

bool validUtf8(const std::string& s)
{
    for (size_t i = 0; i < s.size();) {
        const size_t n = charLen(s, i);
        if (!n) return false;
        i += n;
    }
    return true;
}

std::string latin1ToUtf8(const std::string& s)
{
    std::string o;
    o.reserve(s.size() + s.size() / 4);
    for (const char ch : s) {
        const unsigned char c = (unsigned char)ch;
        if (c < 0x80) {
            o += (char)c;
        } else {
            o += (char)(0xC0 | (c >> 6));
            o += (char)(0x80 | (c & 0x3F));
        }
    }
    return o;
}

std::string sanitize(const std::string& raw, uint32_t eci, size_t maxBytes)
{
    // Never look at more than a code can hold (and a bit).
    std::string s = raw.substr(0, std::min(raw.size(), (size_t)9000));
    if (eci == 26 || validUtf8(s)) {
        // Keep the valid characters (cleanText drops the rest).
    } else if (eci == 20) {
        std::string o;
        for (const char c : s) o += (unsigned char)c < 0x80 ? c : '?';
        s = o;
    } else {
        s = latin1ToUtf8(s);
    }
    std::string o;
    o.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        uint32_t cp = 0;
        const size_t n = charLen(s, i, &cp);
        if (!n) { i++; continue; }
        if (cp == 0x2028 || cp == 0x2029 || cp == 0x85) o += '\n';
        else if (!invisible(cp) && !(cp >= 0x80 && cp < 0xA0)) o.append(s, i, n);   // C1 controls too
        i += n;
    }
    return web::cleanText(o, maxBytes, true);
}

Kind classify(const std::string& text)
{
    const std::string t = trim(text);
    if (startsWithNoCase(t, "otpauth-migration://")) return Kind::OtpMigration;
    if (startsWithNoCase(t, "otpauth://")) return Kind::Otp;
    if (startsWithNoCase(t, "WIFI:")) return Kind::Wifi;
    if (startsWithNoCase(t, "BEGIN:VCARD") || startsWithNoCase(t, "MECARD:")) return Kind::Contact;
    if (startsWithNoCase(t, "BEGIN:VCALENDAR") || startsWithNoCase(t, "BEGIN:VEVENT")) {
        if (upper(t).find("BEGIN:VEVENT") != std::string::npos) return Kind::Event;
        return Kind::Text;
    }
    Link l;
    if (parseLink(t, l)) return Kind::Url;
    return Kind::Text;
}

const char* kindName(Kind k)
{
    switch (k) {
    case Kind::Url: return "Website link";
    case Kind::Contact: return "Contact";
    case Kind::Event: return "Event";
    case Kind::Wifi: return "Wi-Fi network";
    case Kind::Otp:
    case Kind::OtpMigration: return "2FA setup code";
    case Kind::Text: break;
    }
    return "Text";
}

// =================================================================== Wi-Fi

bool parseWifi(const std::string& text, Wifi& out)
{
    out = Wifi{};
    const std::string t = trim(text);
    if (!startsWithNoCase(t, "WIFI:")) return false;
    size_t i = 5;
    bool haveSsid = false;
    while (i < t.size()) {
        if (t[i] == ';') { i++; continue; }   // ";;" ends it; stray ones are skipped
        // KEY:
        const size_t colon = t.find(':', i);
        if (colon == std::string::npos || colon - i > 8) break;
        const std::string key = upper(t.substr(i, colon - i));
        // value up to an unescaped ';'
        std::string val;
        bool quoted = false;
        size_t j = colon + 1;
        const size_t valStart = j;
        for (; j < t.size() && t[j] != ';'; j++) {
            if (t[j] == '\\' && j + 1 < t.size()) { val += t[++j]; continue; }
            val += t[j];
        }
        // A value written in double quotes ("my network") loses them.
        if (j - valStart >= 2 && t[valStart] == '"' && t[j - 1] == '"' && t[j - 2] != '\\') {
            val = val.substr(1, val.size() - 2);
            quoted = true;
        }
        (void)quoted;
        i = j + 1;
        if (key == "S") { out.ssid = line(val, kSsid); haveSsid = !out.ssid.empty(); }
        else if (key == "P") out.password = line(val, kWifiPass);
        else if (key == "T") out.type = upper(line(val, 16));
        else if (key == "H") out.hidden = lower(val) == "true";
        else if (key == "E" || key == "A" || key == "I" || key == "PH2") out.enterprise = true;
    }
    if (out.type.find("EAP") != std::string::npos) out.enterprise = true;
    return haveSsid;
}

std::string wifiSecurity(const Wifi& w)
{
    if (w.enterprise) return "WPA2/WPA3 Enterprise";
    const std::string& t = w.type;
    if (t == "NOPASS" || (t.empty() && w.password.empty())) return "Open (no password)";
    if (t == "WEP") return "WEP (old and weak)";
    if (t == "SAE" || t == "WPA3") return "WPA3";
    if (t.empty() || t == "WPA" || t == "WPA2" || t == "WPA/WPA2") return "WPA/WPA2/WPA3";
    return t;
}

// ================================================================= contacts

bool Card::empty() const
{
    return first.empty() && last.empty() && company.empty() && mobile.empty() && home.empty() && work.empty() &&
           email.empty() && address.empty() && notes.empty() && !birthday;
}

std::string cardName(const Card& c)
{
    std::string n = c.first;
    if (!c.last.empty()) n += (n.empty() ? "" : " ") + c.last;
    if (n.empty()) n = c.company;
    if (n.empty()) n = c.email;
    if (n.empty()) n = c.mobile.empty() ? c.home : c.mobile;
    return n.empty() ? "No name" : n;
}

bool parseVCard(const std::string& text, Card& out)
{
    out = Card{};
    const std::vector<Prop> props = readProps(text);
    bool in = false, done = false;
    std::string fn;
    for (const Prop& p : props) {
        if (p.name == "BEGIN" && upper(trim(p.value)) == "VCARD") { in = true; continue; }
        if (!in) continue;
        if (p.name == "END" && upper(trim(p.value)) == "VCARD") { done = true; break; }
        if (p.name == "N") {
            const auto parts = splitEscaped(p.value, ';');
            out.last = line(parts.size() > 0 ? parts[0] : "", kName);
            out.first = line(parts.size() > 1 ? parts[1] : "", kName);
        } else if (p.name == "FN") {
            fn = line(unescape(p.value), kName);
        } else if (p.name == "ORG") {
            out.company = line(splitEscaped(p.value, ';')[0], kName);
        } else if (p.name == "TEL") {
            addPhone(out, phoneValue(p.value), p.params);
        } else if (p.name == "EMAIL" && out.email.empty()) {
            std::string e = trim(unescape(p.value));
            if (startsWithNoCase(e, "mailto:")) e = e.substr(7);
            out.email = line(e, kEmail);
        } else if (p.name == "ADR" && out.address.empty()) {
            const auto parts = splitEscaped(p.value, ';');
            std::string addr;
            for (size_t i = 2; i < parts.size(); i++) {
                const std::string part = trim(parts[i]);
                if (!part.empty()) addr += (addr.empty() ? "" : "\n") + part;
            }
            if (addr.empty() && !parts.empty()) addr = trim(parts[0]);
            out.address = lines(addr, kAddress);
        } else if (p.name == "BDAY") {
            out.birthday = parseBirthday(p.value);
        } else if (p.name == "TITLE") {
            appendNote(out.notes, "Title: " + line(unescape(p.value), kName));
        } else if (p.name == "URL") {
            appendNote(out.notes, line(unescape(p.value), 300));
        } else if (p.name == "NOTE") {
            appendNote(out.notes, lines(unescape(p.value), kNotes));
        }
    }
    if (!done && !in) return false;
    // No N: use FN as the first name (as Contacts' import does).
    if (out.first.empty() && out.last.empty()) out.first = fn;
    return !out.empty();
}


bool parseMeCard(const std::string& text, Card& out)
{
    out = Card{};
    const std::string t = trim(text);
    if (!startsWithNoCase(t, "MECARD:")) return false;
    // KEY:value;KEY:value;;  with \ escaping \ ; , :
    size_t i = 7;
    int fields = 0;
    while (i < t.size() && fields++ < 64) {
        if (t[i] == ';') { i++; continue; }
        const size_t colon = t.find(':', i);
        if (colon == std::string::npos || colon - i > 12) break;
        const std::string key = upper(t.substr(i, colon - i));
        size_t j = colon + 1;
        std::string rawVal;   // escapes kept, for splitting on commas
        for (; j < t.size() && t[j] != ';'; j++) {
            if (t[j] == '\\' && j + 1 < t.size()) { rawVal += t[j]; rawVal += t[++j]; continue; }
            rawVal += t[j];
        }
        i = j + 1;
        const std::string val = unescape(rawVal);
        if (key == "N") {
            const auto parts = splitEscaped(rawVal, ',');
            out.last = line(trim(parts[0]), kName);
            if (parts.size() > 1) out.first = line(trim(parts[1]), kName);
        } else if (key == "TEL") {
            addPhone(out, phoneValue(val), "");
        } else if (key == "EMAIL" && out.email.empty()) {
            out.email = line(trim(val), kEmail);
        } else if (key == "ADR" && out.address.empty()) {
            const auto parts = splitEscaped(rawVal, ',');
            std::string addr;
            for (const auto& p : parts) {
                const std::string q = trim(p);
                if (!q.empty()) addr += (addr.empty() ? "" : ", ") + q;
            }
            out.address = lines(addr, kAddress);
        } else if (key == "BDAY") {
            out.birthday = parseBirthday(val);
        } else if (key == "ORG") {
            out.company = line(val, kName);
        } else if (key == "NOTE") {
            appendNote(out.notes, lines(val, kNotes));
        } else if (key == "URL") {
            appendNote(out.notes, line(val, 300));
        } else if (key == "NICKNAME") {
            appendNote(out.notes, "Nickname: " + line(val, kName));
        }
    }
    return !out.empty();
}

bool parseContact(const std::string& text, Card& out)
{
    if (startsWithNoCase(trim(text), "MECARD:")) return parseMeCard(text, out);
    return parseVCard(text, out);
}

// =================================================================== events

namespace {
struct When {
    int date = 0;       // packed
    int minutes = -1;   // -1: a date without a time
    bool utc = false;
};

// "20261218", "20261218T123000", "20261218T123000Z" (also with - and :).
bool parseWhen(const std::string& value, When& w)
{
    std::string s;
    for (const char c : trim(value)) if (c != '-' && c != ':') s += c;
    auto num = [&](size_t from, size_t n, int& out) {
        if (from + n > s.size()) return false;
        out = 0;
        for (size_t k = 0; k < n; k++) {
            if (!isdigit((unsigned char)s[from + k])) return false;
            out = out * 10 + (s[from + k] - '0');
        }
        return true;
    };
    int y, m, d;
    if (!num(0, 4, y) || !num(4, 2, m) || !num(6, 2, d) || !validDate(y, m, d) || y == 0) return false;
    w = When{};
    w.date = date::pack(y, m, d);
    if (s.size() == 8) return true;
    if (s[8] != 'T' && s[8] != 't') return false;
    int hh, mm, ss = 0;
    if (!num(9, 2, hh) || !num(11, 2, mm) || hh > 23 || mm > 59) return false;
    num(13, 2, ss);
    w.minutes = hh * 60 + mm;
    w.utc = s.back() == 'Z' || s.back() == 'z';
    return true;
}

// ISO 8601 duration: P1W, P2D, PT1H30M, P1DT2H.
bool parseDuration(const std::string& v, long& minutes)
{
    const std::string s = upper(trim(v));
    size_t i = 0;
    bool neg = false;
    if (i < s.size() && (s[i] == '+' || s[i] == '-')) neg = s[i++] == '-';
    if (i >= s.size() || s[i] != 'P') return false;
    i++;
    long total = 0, n = 0;
    bool haveNum = false, inTime = false;
    for (; i < s.size(); i++) {
        const char c = s[i];
        if (isdigit((unsigned char)c)) {
            if (n > 100000) return false;
            n = n * 10 + (c - '0');
            haveNum = true;
            continue;
        }
        if (c == 'T') { inTime = true; continue; }
        if (!haveNum) return false;
        if (c == 'W') total += n * 7 * 1440;
        else if (c == 'D') total += n * 1440;
        else if (c == 'H' && inTime) total += n * 60;
        else if (c == 'M' && inTime) total += n;
        else if (c == 'S' && inTime) total += n / 60;
        else return false;
        n = 0;
        haveNum = false;
    }
    if (neg || total > 366L * 1440) return false;
    minutes = total;
    return true;
}

// Local time from UTC: date and minutes moved by the zone offset.
void toLocal(When& w, int offset)
{
    if (!w.utc || w.minutes < 0) return;
    int m = w.minutes + offset;
    int days = 0;
    while (m < 0) { m += 1440; days--; }
    while (m >= 1440) { m -= 1440; days++; }
    w.minutes = m;
    if (days) w.date = date::addDays(w.date, days);
}

std::string timeText(int minutes)
{
    char buf[16];
    snprintf(buf, sizeof buf, "%02d:%02d", minutes / 60, minutes % 60);
    return buf;
}
} // namespace

bool parseEvent(const std::string& text, int utcOffsetMinutes, EventInfo& out)
{
    out = EventInfo{};
    const std::vector<Prop> props = readProps(text);
    bool in = false;
    When start, end;
    bool haveStart = false, haveEnd = false;
    long duration = -1;
    std::string location, description, rrule;
    for (const Prop& p : props) {
        if (p.name == "BEGIN" && upper(trim(p.value)) == "VEVENT") { in = true; continue; }
        if (!in) continue;
        if (p.name == "END" && upper(trim(p.value)) == "VEVENT") break;
        if (p.name == "BEGIN") break;   // VALARM and the like: nothing more we use
        if (p.name == "SUMMARY") out.title = line(unescape(p.value), kTitle);
        else if (p.name == "LOCATION") location = line(unescape(p.value), 300);
        else if (p.name == "DESCRIPTION") description = lines(unescape(p.value), kNotes);
        else if (p.name == "RRULE") rrule = upper(trim(p.value));
        else if (p.name == "DTSTART") {
            haveStart = parseWhen(p.value, start);
            if (haveStart && hasParam(p, "TZID")) out.zoned = true;
        } else if (p.name == "DTEND") {
            haveEnd = parseWhen(p.value, end);
        } else if (p.name == "DURATION") {
            if (!parseDuration(p.value, duration)) duration = -1;
        }
    }
    if (!in || !haveStart) return false;
    if (out.title.empty()) out.title = "Event";
    if (start.utc) { out.utc = true; toLocal(start, utcOffsetMinutes); }
    if (haveEnd && end.utc) toLocal(end, utcOffsetMinutes);
    out.date = start.date;
    std::string extra;
    if (start.minutes < 0) {
        out.allDay = true;
        out.start = 0;
        out.end = 0;
        // DTEND of an all-day event is the day after the last one.
        int last = start.date;
        if (haveEnd && end.minutes < 0 && date::diffDays(start.date, end.date) > 1)
            last = date::addDays(end.date, -1);
        else if (!haveEnd && duration >= 2 * 1440)
            last = date::addDays(start.date, (int)(duration / 1440) - 1);
        if (last != start.date) extra = "Until " + date::formatLong(last);
    } else {
        out.start = start.minutes;
        long endAbs = -1;   // minutes after the start day's midnight
        if (haveEnd && end.minutes >= 0) endAbs = date::diffDays(start.date, end.date) * 1440 + end.minutes;
        else if (haveEnd) endAbs = date::diffDays(start.date, end.date) * 1440;
        else if (duration >= 0) endAbs = start.minutes + duration;
        if (endAbs < start.minutes) endAbs = start.minutes + 60;
        if (endAbs > 1439) {
            const int endDate = date::addDays(start.date, (int)(endAbs / 1440));
            extra = "Ends " + date::formatLong(endDate) + " " + timeText((int)(endAbs % 1440));
            out.end = 1439;
        } else {
            out.end = (int)endAbs;
        }
    }
    // Simple repeats only (FREQ alone); anything more is kept in the notes.
    if (!rrule.empty()) {
        const auto parts = splitEscaped(rrule, ';', 24);
        std::string freq;
        bool simple = true;
        for (const auto& part : parts) {
            if (part.rfind("FREQ=", 0) == 0) freq = part.substr(5);
            else if (part == "INTERVAL=1" || part.rfind("WKST=", 0) == 0 || part.empty()) {}
            else simple = false;
        }
        int r = freq == "DAILY" ? 1 : freq == "WEEKLY" ? 2 : freq == "MONTHLY" ? 3 : freq == "YEARLY" ? 4 : 0;
        if (simple && r) out.repeat = r;
        else appendNote(extra, "Repeats: " + line(rrule, 200) + " (not copied)");
    }
    if (!location.empty()) appendNote(out.notes, "Where: " + location);
    appendNote(out.notes, extra);
    appendNote(out.notes, description);
    return true;
}

// ==================================================================== links

bool parseLink(const std::string& text, Link& out)
{
    out = Link{};
    const std::string t = trim(text);
    if (startsWithNoCase(t, "MEBKM:")) {
        size_t i = 6;
        while (i < t.size()) {
            if (t[i] == ';') { i++; continue; }
            const size_t colon = t.find(':', i);
            if (colon == std::string::npos || colon - i > 8) break;
            const std::string key = upper(t.substr(i, colon - i));
            std::string val;
            size_t j = colon + 1;
            // URL values contain ':' and are rarely escaped: read to the next unescaped ';'.
            for (; j < t.size() && t[j] != ';'; j++) {
                if (t[j] == '\\' && j + 1 < t.size()) { val += t[++j]; continue; }
                val += t[j];
            }
            i = j + 1;
            if (key == "TITLE") out.title = line(val, kTitle);
            else if (key == "URL") out.url = trim(val);
        }
        if (!startsWithNoCase(out.url, "http://") && !startsWithNoCase(out.url, "https://")) out.url.clear();
    } else if (startsWithNoCase(t, "http://") || startsWithNoCase(t, "https://")) {
        out.url = t;
    }
    if (out.url.empty() || out.url.size() > kUrl) { out = Link{}; return false; }
    for (const char c : out.url)
        if ((unsigned char)c <= ' ') { out = Link{}; return false; }   // one line, no spaces
    const size_t hostStart = out.url.find("://") + 3;
    if (hostStart >= out.url.size() || out.url[hostStart] == '/') { out = Link{}; return false; }
    return true;
}

// ============================================= otpauth-migration (protobuf)

bool base64Decode(const std::string& in, std::string& out)
{
    out.clear();
    uint32_t acc = 0;
    int bits = 0;
    for (const char c : in) {
        int v;
        if (c >= 'A' && c <= 'Z') v = c - 'A';
        else if (c >= 'a' && c <= 'z') v = c - 'a' + 26;
        else if (c >= '0' && c <= '9') v = c - '0' + 52;
        else if (c == '+' || c == '-') v = 62;
        else if (c == '/' || c == '_') v = 63;
        else if (c == '=') break;
        else if (c == ' ' || c == '\n' || c == '\r') continue;   // a '+' that became a space is lost anyway
        else return false;
        acc = (acc << 6) | (uint32_t)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out += (char)((acc >> bits) & 0xFF);
        }
    }
    return true;
}

namespace {
// A bounded protobuf reader: varints (wire type 0) and length-delimited
// fields (2); 64- and 32-bit fields are skipped. Never reads past `end`.
struct Pb {
    const uint8_t* p;
    const uint8_t* end;
    bool varint(uint64_t& v)
    {
        v = 0;
        for (int shift = 0; shift < 64; shift += 7) {
            if (p >= end) return false;
            const uint8_t b = *p++;
            v |= (uint64_t)(b & 0x7F) << shift;
            if (!(b & 0x80)) return true;
        }
        return false;
    }
    // Next field: number, wire type, and for type 2 its bytes.
    bool next(uint32_t& field, int& type, uint64_t& num, const uint8_t*& bytes, size_t& len)
    {
        uint64_t key;
        if (!varint(key)) return false;
        field = (uint32_t)(key >> 3);
        type = (int)(key & 7);
        switch (type) {
        case 0: return varint(num);
        case 1: if (end - p < 8) return false; p += 8; return true;
        case 5: if (end - p < 4) return false; p += 4; return true;
        case 2: {
            uint64_t n;
            if (!varint(n) || n > (uint64_t)(end - p)) return false;
            bytes = p;
            len = (size_t)n;
            p += n;
            return true;
        }
        default: return false;
        }
    }
};

bool parseOtpParameters(const uint8_t* data, size_t size, otp::Account& a)
{
    Pb pb{data, data + size};
    std::vector<uint8_t> secret;
    std::string name, issuer;
    uint64_t algo = 0, digits = 0, type = 0, counter = 0;
    while (pb.p < pb.end) {
        uint32_t f;
        int t;
        uint64_t num = 0;
        const uint8_t* b = nullptr;
        size_t len = 0;
        if (!pb.next(f, t, num, b, len)) return false;
        if (t == 2 && f == 1) secret.assign(b, b + len);
        else if (t == 2 && f == 2) name.assign((const char*)b, len);
        else if (t == 2 && f == 3) issuer.assign((const char*)b, len);
        else if (t == 0 && f == 4) algo = num;
        else if (t == 0 && f == 5) digits = num;
        else if (t == 0 && f == 6) type = num;
        else if (t == 0 && f == 7) counter = num;
    }
    bool ok = true;
    if (secret.empty() || secret.size() > 128) ok = false;
    if (algo == 4 || algo > 3) ok = false;   // MD5 or unknown
    if (digits > 2) ok = false;
    if (ok) {
        a = otp::Account{};
        a.algo = algo == 2 ? otp::Algo::SHA256 : algo == 3 ? otp::Algo::SHA512 : otp::Algo::SHA1;
        a.digits = digits == 2 ? 8 : 6;
        a.counterBased = type == 1;
        a.counter = counter;
        a.period = 30;
        a.secret = otp::base32Encode(secret);
        name = line(sanitize(name, 0, 200), 120);
        issuer = line(sanitize(issuer, 0, 200), 80);
        // The name is often "Issuer:account".
        const size_t colon = name.find(':');
        if (colon != std::string::npos) {
            const std::string pre = trim(name.substr(0, colon));
            if (issuer.empty()) issuer = pre;
            if (pre == issuer) name = trim(name.substr(colon + 1));
        }
        a.issuer = issuer;
        a.name = name;
    }
    std::fill(secret.begin(), secret.end(), 0);
    return ok;
}
} // namespace

bool parseMigration(const std::string& uri, Migration& out, std::string& error)
{
    out = Migration{};
    const std::string t = trim(uri);
    if (!startsWithNoCase(t, "otpauth-migration://")) { error = "It isn't a Google Authenticator export"; return false; }
    const size_t q = t.find('?');
    std::string data;
    if (q != std::string::npos) {
        size_t pos = q + 1;
        while (pos < t.size()) {
            size_t amp = t.find('&', pos);
            if (amp == std::string::npos) amp = t.size();
            const std::string pair = t.substr(pos, amp - pos);
            if (startsWithNoCase(pair, "data=")) data = otp::percentDecode(pair.substr(5), false);
            pos = amp + 1;
        }
    }
    std::string bytes;
    if (data.empty() || !base64Decode(data, bytes) || bytes.empty()) {
        error = "The export code has no readable data";
        return false;
    }
    Pb pb{(const uint8_t*)bytes.data(), (const uint8_t*)bytes.data() + bytes.size()};
    bool ok = true;
    while (pb.p < pb.end) {
        uint32_t f;
        int ty;
        uint64_t num = 0;
        const uint8_t* b = nullptr;
        size_t len = 0;
        if (!pb.next(f, ty, num, b, len)) { ok = false; break; }
        if (f == 1 && ty == 2) {
            if (out.accounts.size() + out.skipped >= kMaxMigrationAccounts) { ok = false; break; }
            otp::Account a;
            if (parseOtpParameters(b, len, a)) out.accounts.push_back(std::move(a));
            else out.skipped++;
        } else if (f == 3 && ty == 0) {
            out.batchSize = (int)std::min<uint64_t>(num, 1000);
        } else if (f == 4 && ty == 0) {
            out.batchIndex = (int)std::min<uint64_t>(num, 1000);
        }
    }
    std::fill(bytes.begin(), bytes.end(), 0);
    std::fill(data.begin(), data.end(), 0);
    if (!ok) {
        for (auto& a : out.accounts) std::fill(a.secret.begin(), a.secret.end(), 0);
        out = Migration{};
        error = "The export code is damaged";
        return false;
    }
    if (out.batchSize < 1) out.batchSize = 1;
    if (out.accounts.empty()) {
        error = out.skipped ? "None of its accounts can be used here (MD5 or no secret)" : "The export code has no accounts";
        return false;
    }
    return true;
}

} // namespace qr
