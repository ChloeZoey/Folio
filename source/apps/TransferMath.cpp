#include "apps/TransferMath.hpp"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "apps/DataStores.hpp"
#include "core/Date.hpp"

namespace web {

namespace {
std::string lower(std::string s)
{
    for (char& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

std::string trim(const std::string& s)
{
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t')) b--;
    return s.substr(a, b - a);
}

int hexValue(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Length of the valid UTF-8 sequence starting at s[i], 0 if it isn't one.
size_t utf8Len(const std::string& s, size_t i)
{
    const unsigned char c = (unsigned char)s[i];
    size_t n;
    uint32_t cp;
    if (c < 0x80) return 1;
    else if ((c & 0xE0) == 0xC0) { n = 2; cp = c & 0x1F; }
    else if ((c & 0xF0) == 0xE0) { n = 3; cp = c & 0x0F; }
    else if ((c & 0xF8) == 0xF0) { n = 4; cp = c & 0x07; }
    else return 0;
    if (i + n > s.size()) return 0;
    for (size_t k = 1; k < n; k++) {
        const unsigned char d = (unsigned char)s[i + k];
        if ((d & 0xC0) != 0x80) return 0;
        cp = (cp << 6) | (d & 0x3F);
    }
    // Overlong forms, surrogates and values past U+10FFFF.
    if ((n == 2 && cp < 0x80) || (n == 3 && cp < 0x800) || (n == 4 && cp < 0x10000)) return 0;
    if ((cp >= 0xD800 && cp <= 0xDFFF) || cp > 0x10FFFF) return 0;
    return n;
}
} // namespace

std::string Request::header(const char* name) const
{
    for (const auto& h : headers)
        if (h.first == name) return h.second;
    return "";
}

Parse parseRequest(const std::string& buf, size_t maxBytes, Request& out)
{
    const size_t end = buf.find("\r\n\r\n");
    if (end == std::string::npos) return buf.size() > maxBytes ? Parse::TooLarge : Parse::Incomplete;
    if (end > maxBytes) return Parse::TooLarge;

    out = Request();
    // Request line: METHOD SP target SP HTTP/x.y
    const size_t lineEnd = buf.find("\r\n");
    const std::string line = buf.substr(0, lineEnd);
    const size_t sp1 = line.find(' ');
    const size_t sp2 = sp1 == std::string::npos ? sp1 : line.find(' ', sp1 + 1);
    if (sp1 == std::string::npos || sp2 == std::string::npos || sp1 == 0) return Parse::Bad;
    if (line.compare(sp2 + 1, 5, "HTTP/") != 0) return Parse::Bad;
    out.method = line.substr(0, sp1);
    for (char c : out.method)
        if (c < 'A' || c > 'Z') return Parse::Bad;
    const std::string target = line.substr(sp1 + 1, sp2 - sp1 - 1);
    if (target.empty() || target[0] != '/') return Parse::Bad;
    const size_t q = target.find('?');
    out.path = urlDecode(target.substr(0, q), false);
    if (q != std::string::npos) out.query = target.substr(q + 1);

    // Header lines.
    size_t pos = lineEnd + 2;
    while (pos < end) {
        size_t e = buf.find("\r\n", pos);
        if (e == std::string::npos || e > end) e = end;
        const std::string h = buf.substr(pos, e - pos);
        pos = e + 2;
        const size_t colon = h.find(':');
        if (colon == std::string::npos || colon == 0) return Parse::Bad;
        out.headers.emplace_back(lower(h.substr(0, colon)), trim(h.substr(colon + 1)));
    }

    if (!out.header("transfer-encoding").empty()) return Parse::Bad;
    size_t length = 0;
    const std::string cl = out.header("content-length");
    if (!cl.empty()) {
        for (char c : cl)
            if (c < '0' || c > '9') return Parse::Bad;
        if (cl.size() > 9) return Parse::TooLarge;
        length = (size_t)strtoul(cl.c_str(), nullptr, 10);
    }
    const size_t bodyStart = end + 4;
    if (bodyStart + length > maxBytes) return Parse::TooLarge;
    if (buf.size() < bodyStart + length) return Parse::Incomplete;
    out.body = buf.substr(bodyStart, length);
    return Parse::Done;
}

const char* statusText(int code)
{
    switch (code) {
    case 200: return "OK";
    case 303: return "See Other";
    case 400: return "Bad Request";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 413: return "Payload Too Large";
    case 429: return "Too Many Requests";
    case 500: return "Internal Server Error";
    case 503: return "Service Unavailable";
    default: return "Unknown";
    }
}

std::string urlDecode(const std::string& s, bool plusIsSpace)
{
    std::string o;
    o.reserve(s.size());
    for (size_t i = 0; i < s.size(); i++) {
        const char c = s[i];
        if (c == '+' && plusIsSpace) o += ' ';
        else if (c == '%' && i + 2 < s.size() && hexValue(s[i + 1]) >= 0 && hexValue(s[i + 2]) >= 0) {
            o += (char)(hexValue(s[i + 1]) * 16 + hexValue(s[i + 2]));
            i += 2;
        } else o += c;
    }
    return o;
}

Form parseForm(const std::string& s)
{
    Form f;
    size_t pos = 0;
    while (pos <= s.size()) {
        size_t amp = s.find('&', pos);
        if (amp == std::string::npos) amp = s.size();
        const std::string pair = s.substr(pos, amp - pos);
        if (!pair.empty()) {
            const size_t eq = pair.find('=');
            if (eq == std::string::npos) f.emplace_back(urlDecode(pair), "");
            else f.emplace_back(urlDecode(pair.substr(0, eq)), urlDecode(pair.substr(eq + 1)));
        }
        pos = amp + 1;
    }
    return f;
}

std::string formValue(const Form& form, const char* key)
{
    for (const auto& kv : form)
        if (kv.first == key) return kv.second;
    return "";
}

std::string cookieValue(const std::string& header, const char* name)
{
    const size_t n = strlen(name);
    size_t pos = 0;
    while (pos < header.size()) {
        size_t semi = header.find(';', pos);
        if (semi == std::string::npos) semi = header.size();
        const std::string part = trim(header.substr(pos, semi - pos));
        if (part.size() > n && part.compare(0, n, name) == 0 && part[n] == '=') return part.substr(n + 1);
        pos = semi + 1;
    }
    return "";
}

std::string htmlEscape(const std::string& s)
{
    std::string o;
    o.reserve(s.size() + s.size() / 8);
    for (char c : s) {
        switch (c) {
        case '&': o += "&amp;"; break;
        case '<': o += "&lt;"; break;
        case '>': o += "&gt;"; break;
        case '"': o += "&quot;"; break;
        case '\'': o += "&#39;"; break;
        default: o += c;
        }
    }
    return o;
}

std::string htmlLines(const std::string& s)
{
    std::string o;
    for (const char c : htmlEscape(s)) {
        if (c == '\n') o += "<br>\n";
        else o += c;
    }
    return o;
}

std::string cleanText(const std::string& s, size_t maxBytes, bool multiline)
{
    std::string o;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = (unsigned char)s[i];
        if (c == '\r' || c == '\n') {
            o += multiline ? '\n' : ' ';
            i += (c == '\r' && i + 1 < s.size() && s[i + 1] == '\n') ? 2 : 1;
            continue;
        }
        if (c == '\t') { o += multiline ? '\t' : ' '; i++; continue; }
        if (c < 0x20 || c == 0x7F) { i++; continue; }
        const size_t n = utf8Len(s, i);
        if (!n) { i++; continue; }
        o.append(s, i, n);
        i += n;
    }
    // Trim blanks (spaces, tabs, newlines) at both ends.
    size_t a = 0, b = o.size();
    while (a < b && (o[a] == ' ' || o[a] == '\n' || o[a] == '\t')) a++;
    while (b > a && (o[b - 1] == ' ' || o[b - 1] == '\n' || o[b - 1] == '\t')) b--;
    o = o.substr(a, b - a);
    if (o.size() > maxBytes) {
        size_t cut = maxBytes;
        while (cut > 0 && ((unsigned char)o[cut] & 0xC0) == 0x80) cut--;   // not inside a character
        o.resize(cut);
    }
    return o;
}

bool sameSecret(const std::string& a, const std::string& b)
{
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (size_t i = 0; i < a.size(); i++) diff |= (unsigned char)(a[i] ^ b[i]);
    return diff == 0;
}

bool formFromSelf(const std::string& origin, const std::string& secFetchSite, const std::string& self)
{
    if (!secFetchSite.empty()) return secFetchSite == "same-origin" || secFetchSite == "none";
    return origin.empty() || origin == self;
}

std::string httpsOrigin(const std::string& ip, int port)
{
    return "https://" + ip + (port == 443 ? std::string() : ":" + std::to_string(port));
}

bool hostMatches(const std::string& h, const std::string& ip, int port)
{
    return h == ip || h == ip + ":" + std::to_string(port);
}

std::string httpsRedirect(const std::string& head, const std::string& ip, int httpsPort)
{
    const size_t eol = head.find("\r\n");
    if (eol == std::string::npos && head.size() < 4096) return "";
    // "GET /path HTTP/1.1": keep the path if it's plain.
    std::string target = "/";
    const std::string line = head.substr(0, eol == std::string::npos ? 0 : eol);
    const size_t a = line.find(' ');
    const size_t b = a == std::string::npos ? std::string::npos : line.find(' ', a + 1);
    if (b != std::string::npos && b > a + 1 && line[a + 1] == '/' && b - a - 1 <= 1024) {
        std::string t = line.substr(a + 1, b - a - 1);
        bool plain = t.compare(0, 2, "//") != 0;   // "//host" would leave this address
        for (char c : t) plain = plain && c > ' ' && c < 127 && c != '"' && c != '<' && c != '>' && c != '\\';
        if (plain) target = t;
    }
    const std::string to = httpsOrigin(ip, httpsPort) + target;
    const std::string body = "Folio is at " + to + "\n";
    return "HTTP/1.1 302 Found\r\n"
           "Location: " + to + "\r\n"
           "Content-Type: text/plain; charset=utf-8\r\n"
           "Content-Length: " + std::to_string(body.size()) + "\r\n"
           "Connection: close\r\n"
           "Cache-Control: no-store\r\n"
           "\r\n" + body;
}

std::string x509Time(int64_t t)
{
    // Days to a civil date (Howard Hinnant's algorithm): no gmtime, so the
    // host tests and the 3DS agree.
    int64_t days = t / 86400, secs = t % 86400;
    if (secs < 0) { secs += 86400; days--; }
    days += 719468;
    const int64_t era = (days >= 0 ? days : days - 146096) / 146097;
    const int64_t doe = days - era * 146097;
    const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int64_t mp = (5 * doy + 2) / 153;
    const int d = (int)(doy - (153 * mp + 2) / 5 + 1);
    const int m = (int)(mp < 10 ? mp + 3 : mp - 9);
    const int y = (int)(yoe + era * 400 + (m <= 2));
    char buf[24];
    snprintf(buf, sizeof buf, "%04d%02d%02d%02d%02d%02d", y, m, d, (int)(secs / 3600), (int)(secs / 60 % 60),
             (int)(secs % 60));
    return buf;
}

std::vector<uint8_t> subjectAltNameIp(const std::string& ip)
{
    unsigned v[4];
    char tail;
    if (sscanf(ip.c_str(), "%3u.%3u.%3u.%3u%c", &v[0], &v[1], &v[2], &v[3], &tail) != 4) return {};
    std::vector<uint8_t> der = {0x30, 0x06, 0x87, 0x04};
    for (unsigned x : v) {
        if (x > 255) return {};
        der.push_back((uint8_t)x);
    }
    return der;
}

std::string fingerprintText(const uint8_t* hash, size_t bytes)
{
    static const char* const kDigits = "0123456789ABCDEF";
    std::string s;
    for (size_t i = 0; i < bytes; i++) {
        if (i) s += i % 4 == 0 ? "  " : " ";
        s += kDigits[hash[i] >> 4];
        s += kDigits[hash[i] & 15];
    }
    return s;
}

bool isPairCode(const std::string& s)
{
    if (s.size() != 6) return false;
    for (char c : s)
        if (c < '0' || c > '9') return false;
    return true;
}

int PairThrottle::secondsLeft(uint64_t nowMs) const
{
    return nowMs >= until_ ? 0 : (int)((until_ - nowMs + 999) / 1000);
}

void PairThrottle::fail(uint64_t nowMs)
{
    failures_++;
    if (failures_ < 5) return;
    int shift = failures_ - 5;
    if (shift > 7) shift = 7;
    uint64_t wait = 30000ULL << shift;   // 30 s, 1 min, 2 min ... about an hour
    if (wait > 3600000ULL) wait = 3600000ULL;
    until_ = nowMs + wait;
}

// ---------------------------------------------------------------- iCalendar
std::string icsEscape(const std::string& s)
{
    std::string o;
    for (char c : s) {
        if (c == '\\' || c == ';' || c == ',') { o += '\\'; o += c; }
        else if (c == '\n') o += "\\n";
        else if (c == '\r') continue;
        else o += c;
    }
    return o;
}

std::string icsFold(const std::string& line)
{
    std::string o;
    size_t lineBytes = 0;
    for (size_t i = 0; i < line.size();) {
        // Whole UTF-8 characters only: never split one across a fold.
        size_t n = 1;
        const unsigned char c = (unsigned char)line[i];
        if (c >= 0xF0) n = 4;
        else if (c >= 0xE0) n = 3;
        else if (c >= 0xC0) n = 2;
        if (i + n > line.size()) n = line.size() - i;
        if (lineBytes + n > 75) {
            o += "\r\n ";
            lineBytes = 1;
        }
        o.append(line, i, n);
        lineBytes += n;
        i += n;
    }
    return o + "\r\n";
}

namespace {
std::string icsDate(int packed)
{
    char b[16];
    snprintf(b, sizeof b, "%08d", packed);
    return b;
}

std::string icsDateTime(int packed, int minutes)
{
    const int day = minutes / (24 * 60);
    minutes %= 24 * 60;
    char b[32];
    snprintf(b, sizeof b, "%08dT%02d%02d00", day ? date::addDays(packed, day) : packed, minutes / 60, minutes % 60);
    return b;
}
} // namespace

std::string icsText(const std::vector<Event>& events, const std::string& stamp)
{
    std::string o = "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nPRODID:-//Folio//Folio for 3DS//EN\r\nCALSCALE:GREGORIAN\r\n";
    for (const Event& e : events) {
        if (!e.date) continue;
        o += "BEGIN:VEVENT\r\n";
        o += "UID:folio-event-" + std::to_string(e.id) + "@folio\r\n";
        o += "DTSTAMP:" + stamp + "\r\n";
        if (e.allDay) {
            o += "DTSTART;VALUE=DATE:" + icsDate(e.date) + "\r\n";
            o += "DTEND;VALUE=DATE:" + icsDate(date::addDays(e.date, 1)) + "\r\n";
        } else {
            const int end = e.end > e.start ? e.end : e.start + 60;
            o += "DTSTART:" + icsDateTime(e.date, e.start) + "\r\n";
            o += "DTEND:" + icsDateTime(e.date, end) + "\r\n";
        }
        static const char* const kFreq[] = {nullptr, "DAILY", "WEEKLY", "MONTHLY", "YEARLY"};
        if (e.repeat > 0 && e.repeat < 5) o += std::string("RRULE:FREQ=") + kFreq[e.repeat] + "\r\n";
        o += icsFold("SUMMARY:" + icsEscape(e.title.empty() ? std::string("Event") : e.title));
        if (!e.notes.empty()) o += icsFold("DESCRIPTION:" + icsEscape(e.notes));
        o += "END:VEVENT\r\n";
    }
    return o + "END:VCALENDAR\r\n";
}

// ---------------------------------------------------------------------- tar
void tarHeader(unsigned char out[512], const std::string& name, uint64_t size, int64_t mtime)
{
    memset(out, 0, 512);
    memcpy(out, name.data(), name.size() < 99 ? name.size() : 99);
    auto octal = [&](size_t at, size_t width, uint64_t v) {   // width-1 digits, then NUL
        char b[24];
        snprintf(b, sizeof b, "%0*llo", (int)(width - 1), (unsigned long long)v);
        memcpy(out + at, b, width - 1);
    };
    octal(100, 8, 0644);                         // mode
    octal(108, 8, 0);                            // uid
    octal(116, 8, 0);                            // gid
    octal(124, 12, size);
    octal(136, 12, mtime < 0 ? 0 : (uint64_t)mtime);
    out[156] = '0';                              // regular file
    memcpy(out + 257, "ustar", 6);               // magic with its NUL
    memcpy(out + 263, "00", 2);                  // version
    memcpy(out + 265, "folio", 5);               // uname
    memcpy(out + 297, "folio", 5);               // gname
    // Checksum: the header's bytes summed with the checksum field as spaces.
    memset(out + 148, ' ', 8);
    unsigned sum = 0;
    for (int i = 0; i < 512; i++) sum += out[i];
    char b[16];
    snprintf(b, sizeof b, "%06o", sum);
    memcpy(out + 148, b, 6);
    out[154] = 0;
    out[155] = ' ';
}

uint64_t tarSize(const std::vector<uint64_t>& sizes)
{
    uint64_t total = 1024;   // two zero blocks end the archive
    for (uint64_t s : sizes) total += 512 + s + tarPadding(s);
    return total;
}

// ---------------------------------------------------------------- pairing
bool pairRequest(const Request& req, std::string& code)
{
    code.clear();
    if (req.path != "/pair") return false;
    if (req.method == "POST") {
        code = formValue(parseForm(req.body), "code");
        return true;
    }
    if (req.method != "GET") return false;
    const Form q = parseForm(req.query);
    bool has = false;
    for (const auto& kv : q) has |= kv.first == "code";
    if (!has) return false;   // a plain visit to /pair: not an attempt
    code = formValue(q, "code");
    return true;
}

PairCheck checkPair(const std::string& offered, const std::string& code, PairThrottle& throttle, uint64_t nowMs)
{
    if (throttle.secondsLeft(nowMs) > 0) return PairCheck::Wait;
    if (!isPairCode(offered) || code.empty() || !sameSecret(offered, code)) {
        throttle.fail(nowMs);
        return PairCheck::Wrong;
    }
    throttle.succeed();
    return PairCheck::Paired;
}

std::string pairUrl(const std::string& ip, int port, const std::string& code)
{
    return httpsOrigin(ip, port) + "/pair?code=" + code;
}

std::string sessionCookie(const char* name, const std::string& token)
{
    return std::string(name) + "=" + token + "; Path=/; Secure; HttpOnly; SameSite=Strict";
}

} // namespace web
