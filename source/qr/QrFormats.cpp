#include "qr/QrFormats.hpp"

#include <cstdio>

#include "apps/TransferMath.hpp"
#include "core/Date.hpp"
#include "qr/QrImage.hpp"
#include "third_party/qrcodegen/qrcodegen.h"

namespace qrfmt {

namespace {
std::string trim(const std::string& s)
{
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\n' || s[a] == '\t' || s[a] == '\r')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\n' || s[b - 1] == '\t' || s[b - 1] == '\r')) b--;
    return s.substr(a, b - a);
}

// vCard 3.0 and iCalendar share their escaping (\\ \; \, \n) and folding.
std::string prop(const std::string& name, const std::string& value) { return web::icsFold(name + ":" + value); }
std::string text(const std::string& name, const std::string& value) { return prop(name, web::icsEscape(value)); }

std::string stamp(int packed, int minutes, bool utc)
{
    const date::Ymd d = date::unpack(packed);
    char buf[32];
    if (minutes < 0) snprintf(buf, sizeof buf, "%04d%02d%02d", d.y, d.m, d.d);
    else snprintf(buf, sizeof buf, "%04d%02d%02dT%02d%02d00%s", d.y, d.m, d.d, minutes / 60, minutes % 60, utc ? "Z" : "");
    return buf;
}
} // namespace

std::string vcard(const qr::Card& c)
{
    std::string o = "BEGIN:VCARD\r\nVERSION:3.0\r\n";
    o += prop("N", web::icsEscape(c.last) + ";" + web::icsEscape(c.first) + ";;;");
    o += text("FN", qr::cardName(c));
    if (!c.company.empty()) o += text("ORG", c.company);
    if (!c.mobile.empty()) o += text("TEL;TYPE=CELL", c.mobile);
    if (!c.home.empty()) o += text("TEL;TYPE=HOME", c.home);
    if (!c.work.empty()) o += text("TEL;TYPE=WORK", c.work);
    if (!c.email.empty()) o += text("EMAIL", c.email);
    // Folio keeps an address as lines: they go in the street field, which
    // phones show as written.
    if (!c.address.empty()) o += prop("ADR;TYPE=HOME", ";;" + web::icsEscape(c.address) + ";;;;");
    if (c.birthday) {
        const date::Ymd b = date::unpack(c.birthday);
        char buf[16];
        if (b.y) snprintf(buf, sizeof buf, "%04d-%02d-%02d", b.y, b.m, b.d);
        else snprintf(buf, sizeof buf, "--%02d-%02d", b.m, b.d);
        o += prop("BDAY", buf);
    }
    if (!c.notes.empty()) o += text("NOTE", c.notes);
    return o + "END:VCARD\r\n";
}

std::string vevent(const qr::EventInfo& e, bool zoneKnown, int offset)
{
    std::string o = "BEGIN:VEVENT\r\n";
    o += text("SUMMARY", e.title.empty() ? std::string("Event") : e.title);
    if (e.allDay) {
        o += prop("DTSTART;VALUE=DATE", stamp(e.date, -1, false));
        o += prop("DTEND;VALUE=DATE", stamp(date::addDays(e.date, 1), -1, false));
    } else {
        auto when = [&](int minutes) {
            int d = e.date, m = minutes;
            if (zoneKnown) {   // local wall time to UTC
                m -= offset;
                while (m < 0) { m += 1440; d = date::addDays(d, -1); }
                while (m >= 1440) { m -= 1440; d = date::addDays(d, 1); }
            }
            return stamp(d, m, zoneKnown);
        };
        const int end = e.end > e.start ? e.end : e.start + 60;
        o += prop("DTSTART", when(e.start));
        o += prop("DTEND", end >= 1440 ? when(1439) : when(end));
    }
    static const char* const kFreq[] = {nullptr, "DAILY", "WEEKLY", "MONTHLY", "YEARLY"};
    if (e.repeat >= 1 && e.repeat <= 4) o += prop("RRULE", std::string("FREQ=") + kFreq[e.repeat]);
    if (!e.notes.empty()) o += text("DESCRIPTION", e.notes);
    return o + "END:VEVENT\r\n";
}

std::string wifiEscape(const std::string& s)
{
    std::string o;
    for (const char c : s) {
        if (c == '\\' || c == ';' || c == ',' || c == ':' || c == '"') o += '\\';
        o += c;
    }
    return o;
}

std::string wifi(const std::string& ssid, const std::string& password, const std::string& type, bool hidden)
{
    const bool open = type == "nopass" || password.empty();
    std::string o = "WIFI:T:" + std::string(open ? "nopass" : type) + ";S:" + wifiEscape(ssid) + ";";
    if (!open) o += "P:" + wifiEscape(password) + ";";
    if (hidden) o += "H:true;";
    return o + ";";
}

std::string noteText(const std::string& body)
{
    const std::string t = trim(body);
    qr::Link link;
    if (qr::parseLink(t, link)) return link.url;   // only a link
    return t;
}

std::string listText(const std::string& name, const std::vector<std::pair<std::string, bool>>& items)
{
    std::string o = trim(name).empty() ? std::string("List") : trim(name);
    for (const auto& it : items) o += std::string("\n") + (it.second ? "\xE2\x98\x91 " : "\xE2\x98\x90 ") + it.first;
    return o;
}

std::string uriEscape(const std::string& s)
{
    static const char kHex[] = "0123456789ABCDEF";
    std::string o;
    for (const char ch : s) {
        const unsigned char c = (unsigned char)ch;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.' ||
            c == '_' || c == '~') {
            o += (char)c;
        } else {
            o += '%';
            o += kHex[c >> 4];
            o += kHex[c & 15];
        }
    }
    return o;
}

std::string otpauthUri(const otp::Account& a)
{
    std::string label = a.issuer.empty() ? uriEscape(a.name) : uriEscape(a.issuer) + ":" + uriEscape(a.name);
    std::string o = std::string("otpauth://") + (a.counterBased ? "hotp/" : "totp/") + label + "?secret=" + a.secret;
    if (!a.issuer.empty()) o += "&issuer=" + uriEscape(a.issuer);
    if (a.algo != otp::Algo::SHA1) o += std::string("&algorithm=") + otp::algoName(a.algo);
    if (a.digits != 6) o += "&digits=" + std::to_string(a.digits);
    if (a.counterBased) o += "&counter=" + std::to_string((unsigned long long)a.counter);
    else if (a.period != 30) o += "&period=" + std::to_string(a.period);
    return o;
}

// ------------------------------------------------------------- the code

void Fit::wipe()
{
    if (!modules.empty()) qrimg::wipeBytes(modules.data(), modules.size());
    modules.clear();
    version = size = 0;
}

bool encodeForScreen(const std::string& textIn, Fit& out, int maxVersion)
{
    out.wipe();
    if (maxVersion < 1 || maxVersion > qrcodegen_VERSION_MAX) return false;
    if (textIn.find('\0') != std::string::npos) return false;   // the encoder takes C strings
    const size_t len = (size_t)qrcodegen_BUFFER_LEN_FOR_VERSION(maxVersion);
    std::vector<uint8_t> code(len), temp(len);
    bool ok = false;
    for (int pass = 0; pass < 2 && !ok; pass++) {
        const qrcodegen_Ecc ecc = pass == 0 ? qrcodegen_Ecc_MEDIUM : qrcodegen_Ecc_LOW;
        ok = qrcodegen_encodeText(textIn.c_str(), temp.data(), code.data(), ecc, qrcodegen_VERSION_MIN, maxVersion,
                                  qrcodegen_Mask_AUTO, false);
        if (ok) out.lowEcc = pass == 1;
    }
    if (ok) {
        out.size = qrcodegen_getSize(code.data());
        out.version = (out.size - 17) / 4;
        out.modules.resize((size_t)out.size * out.size);
        for (int y = 0; y < out.size; y++)
            for (int x = 0; x < out.size; x++) out.modules[(size_t)y * out.size + x] = qrcodegen_getModule(code.data(), x, y);
    }
    qrimg::wipeBytes(code.data(), code.size());
    qrimg::wipeBytes(temp.data(), temp.size());
    return ok;
}

int modulePixels(int size, int pixels, int cap)
{
    const int n = (pixels) / (size + 8);
    return n < cap ? n : cap;
}

} // namespace qrfmt
