#include "beam/PalmFormats.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "beam/NotePad.hpp"
#include "core/Date.hpp"

namespace beam {
namespace palm {

// ------------------------------------------------------------------ charset
namespace {
// Windows-1252 0x80..0x9F (0 = unused).
const unsigned short kCp1252[32] = {
    0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
    0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178};

void putUtf8(std::string& o, unsigned cp)
{
    if (cp < 0x80) o += (char)cp;
    else if (cp < 0x800) { o += (char)(0xC0 | cp >> 6); o += (char)(0x80 | (cp & 0x3F)); }
    else { o += (char)(0xE0 | cp >> 12); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
}

// Decodes one UTF-8 character at s[i]; returns its length (0 if invalid).
int utf8At(const std::string& s, size_t i, unsigned& cp)
{
    const unsigned char c = (unsigned char)s[i];
    int len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
    if (!len || i + len > s.size()) return 0;
    cp = len == 1 ? c : len == 2 ? (c & 0x1F) : len == 3 ? (c & 0x0F) : (c & 0x07);
    for (int k = 1; k < len; k++) {
        const unsigned char d = (unsigned char)s[i + k];
        if ((d & 0xC0) != 0x80) return 0;
        cp = cp << 6 | (d & 0x3F);
    }
    return len;
}

bool isValidUtf8(const std::string& s, bool& multibyte)
{
    multibyte = false;
    for (size_t i = 0; i < s.size();) {
        unsigned cp;
        const int n = utf8At(s, i, cp);
        if (!n) return false;
        if (n > 1) multibyte = true;
        i += n;
    }
    return true;
}

bool isAscii(const std::string& s)
{
    for (char c : s) if ((unsigned char)c >= 0x80) return false;
    return true;
}
} // namespace

std::string toPalmCharset(const std::string& s)
{
    std::string o;
    for (size_t i = 0; i < s.size();) {
        unsigned cp;
        int n = utf8At(s, i, cp);
        if (!n) { o += '?'; i++; continue; }
        i += n;
        if (cp < 0x80 || (cp >= 0xA0 && cp <= 0xFF)) { o += (char)cp; continue; }
        char mapped = '?';
        for (int k = 0; k < 32; k++) if (kCp1252[k] && kCp1252[k] == cp) mapped = (char)(0x80 + k);
        o += mapped;
    }
    return o;
}

std::string fromPalmCharset(const std::string& b)
{
    std::string o;
    for (unsigned char c : b) {
        if (c < 0x80) o += (char)c;
        else if (c < 0xA0) { if (kCp1252[c - 0x80]) putUtf8(o, kCp1252[c - 0x80]); }
        else putUtf8(o, c);
    }
    return o;
}

std::string qpEncode(const std::string& s)
{
    static const char* hx = "0123456789ABCDEF";
    std::string o;
    for (unsigned char c : s) {
        if ((c >= 33 && c <= 126 && c != '=') || c == ' ') o += (char)c;
        else { o += '='; o += hx[c >> 4]; o += hx[c & 15]; }
    }
    // A space at the very end must be encoded.
    if (!o.empty() && o.back() == ' ') { o.pop_back(); o += "=20"; }
    return o;
}

std::string qpDecode(const std::string& s)
{
    std::string o;
    auto hex = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '=' && i + 2 < s.size()) {
            const int a = hex(s[i + 1]), b = hex(s[i + 2]);
            if (a >= 0 && b >= 0) { o += (char)(a * 16 + b); i += 2; continue; }
        }
        o += s[i];
    }
    return o;
}

// ------------------------------------------------------------------ export
namespace {
std::string crlf(const std::string& s)
{
    std::string o;
    for (char c : s) {
        if (c == '\r') continue;
        if (c == '\n') o += "\r\n";
        else o += c;
    }
    return o;
}

// vCard/vCalendar escaping for values written as they are (2.1 style: only
// ';' is special in structured values).
std::string semi(const std::string& s)
{
    std::string o;
    for (char c : s) { if (c == ';') o += '\\'; o += c; }
    return o;
}

// "NAME[;params]:value" with the Palm character set; quoted-printable when
// the value has line breaks or non-ASCII characters.
std::string prop(const std::string& name, const std::string& utf8Value)
{
    const std::string v = toPalmCharset(utf8Value);
    const bool multi = v.find('\n') != std::string::npos;
    const bool ascii = isAscii(v);
    if (!multi && ascii) return name + ":" + v + "\r\n";
    std::string params;
    if (!ascii) params += ";CHARSET=ISO-8859-1";
    params += ";ENCODING=QUOTED-PRINTABLE";
    return name + params + ":" + qpEncode(crlf(v)) + "\r\n";
}

std::string ymd(int packed)
{
    char b[16];
    const date::Ymd d = date::unpack(packed);
    snprintf(b, sizeof b, "%04d%02d%02d", d.y, d.m, d.d);
    return b;
}

std::string hms(int minutes)
{
    char b[16];
    snprintf(b, sizeof b, "T%02d%02d00", minutes / 60, minutes % 60);
    return b;
}

// ASCII file name from a title: letters, digits, spaces and a few marks,
// at most `max` bytes before the extension.
std::string fileName(const std::string& title, const char* ext, const char* fallback)
{
    std::string base;
    for (char c : toPalmCharset(title)) {
        const unsigned char u = (unsigned char)c;
        if (isalnum(u) || c == ' ' || c == '-' || c == '_' || c == '\'' || c == '&' || c == ',') base += c;
        else if (c == '\n') break;
    }
    while (!base.empty() && base.back() == ' ') base.pop_back();
    while (!base.empty() && base.front() == ' ') base.erase(base.begin());
    const size_t room = 32 - 1 - strlen(ext);
    if (base.size() > room) base.resize(room);
    while (!base.empty() && base.back() == ' ') base.pop_back();
    if (base.empty()) base = fallback;
    return base + "." + ext;
}

std::string cutUtf8(const std::string& s, size_t max)
{
    if (s.size() <= max) return s;
    size_t n = max;
    while (n > 0 && ((unsigned char)s[n] & 0xC0) == 0x80) n--;
    return s.substr(0, n);
}
} // namespace

std::string vcard(const Contact& c)
{
    std::string o = "BEGIN:VCARD\r\nVERSION:2.1\r\n";
    o += prop("N", semi(c.last) + ";" + semi(c.first));
    if (!c.company.empty()) o += prop("ORG", semi(c.company));
    if (!c.work.empty()) o += prop("TEL;WORK;VOICE", c.work);
    if (!c.home.empty()) o += prop("TEL;HOME;VOICE", c.home);
    if (!c.mobile.empty()) o += prop("TEL;CELL", c.mobile);
    if (!c.email.empty()) o += prop("EMAIL;INTERNET", c.email);
    if (!c.address.empty()) {
        // Palm has street, city, state, zip, country: the whole address goes
        // in the street field, lines and all.
        o += prop("ADR", ";;" + semi(c.address) + ";;;;");
    }
    std::string note = cutUtf8(c.notes, 3500);
    if (c.birthday) {
        const date::Ymd b = date::unpack(c.birthday);
        char d[40];
        if (b.y) snprintf(d, sizeof d, "Birthday: %s %d, %d", date::monthShort(b.m), b.d, b.y);
        else snprintf(d, sizeof d, "Birthday: %s %d", date::monthShort(b.m), b.d);
        note += std::string(note.empty() ? "" : "\n") + d;   // Palm OS 3.5 Address has no birthday field
        if (b.y) o += "BDAY:" + ymd(c.birthday) + "\r\n";
    }
    if (!note.empty()) o += prop("NOTE", note);
    o += "END:VCARD\r\n";
    return o;
}

std::string vcalEvent(const Event& e)
{
    std::string o = "BEGIN:VCALENDAR\r\nVERSION:1.0\r\nBEGIN:VEVENT\r\n";
    if (e.allDay) {
        o += "DTSTART:" + ymd(e.date) + "\r\n";
    } else {
        o += "DTSTART:" + ymd(e.date) + hms(e.start) + "\r\n";
        o += "DTEND:" + ymd(e.date) + hms(std::min(std::max(e.end, e.start), 23 * 60 + 59)) + "\r\n";
    }
    const date::Ymd d = date::unpack(e.date);
    static const char* const kDays[] = {"SU", "MO", "TU", "WE", "TH", "FR", "SA"};
    char rule[48] = "";
    switch (e.repeat) {
    case events::Daily: snprintf(rule, sizeof rule, "D1 #0"); break;
    case events::Weekly: snprintf(rule, sizeof rule, "W1 %s #0", kDays[date::weekday(d.y, d.m, d.d)]); break;
    case events::Monthly: snprintf(rule, sizeof rule, "MD1 %d #0", d.d); break;
    case events::Yearly: snprintf(rule, sizeof rule, "MD12 %d #0", d.d); break;
    default: break;
    }
    if (rule[0]) o += std::string("RRULE:") + rule + "\r\n";
    o += prop("DESCRIPTION", e.title);
    if (!e.notes.empty()) o += prop("ATTACH", cutUtf8(e.notes, 3500));
    o += "END:VEVENT\r\nEND:VCALENDAR\r\n";
    return o;
}

std::string vcalTodo(const Task& t)
{
    std::string o = "BEGIN:VCALENDAR\r\nVERSION:1.0\r\nBEGIN:VTODO\r\n";
    if (t.due) o += "DUE:" + ymd(t.due) + "\r\n";
    o += std::string("STATUS:") + (t.done ? "COMPLETED" : "NEEDS ACTION") + "\r\n";
    o += "PRIORITY:" + std::to_string(std::min(5, std::max(1, t.priority))) + "\r\n";
    o += prop("DESCRIPTION", t.title);
    if (!t.notes.empty()) o += prop("ATTACH", cutUtf8(t.notes, 3500));
    o += "END:VTODO\r\nEND:VCALENDAR\r\n";
    return o;
}

std::string memoText(const std::string& body)
{
    std::string t = toPalmCharset(body);
    if (t.size() > kMemoBytes) t.resize(kMemoBytes);
    return crlf(t) + "\r\n";
}

std::string memoName(const std::string& body)
{
    // Palm names a beamed memo after the first two words of its first line.
    std::string first = body.substr(0, body.find('\n')), two;
    int words = 0;
    bool in = false;
    for (char c : first) {
        const bool sp = c == ' ' || c == '\t';
        if (!sp && !in && ++words > 2) break;
        in = !sp;
        two += c;
    }
    return fileName(two, "txt", "Memo");
}

bool toObject(const Item& it, obex::Object& o)
{
    o = obex::Object();
    switch (it.kind) {
    case Kind::Contact:
        o.body = vcard(it.contact);
        o.name = fileName(title(it), "vcf", "Contact");
        o.type = "text/x-vCard";
        o.creator = obex::fourCC("addr");
        break;
    case Kind::Event:
        o.body = vcalEvent(it.event);
        o.name = fileName(it.event.title, "vcs", "Event");
        o.type = "text/x-vCalendar";
        o.creator = obex::fourCC("date");
        break;
    case Kind::Task:
        o.body = vcalTodo(it.task);
        o.name = fileName(it.task.title, "vcs", "To Do");
        o.type = "text/x-vCalendar";
        o.creator = obex::fourCC("date");
        break;
    case Kind::Note:
        if (it.note.scribble) {   // to the Palm's Note Pad, as a picture
            notepad::Image img;
            if (!notepad::imageFromInk(it.ink, img)) return false;
            img.title = it.note.body.substr(0, it.note.body.find('\n'));
            notepad::Stamp when;
            const long long ms = it.note.modified > 0 ? it.note.modified : 0;
            const date::Ymd d = date::unpack(date::fromDays((long)(ms / 86400000)));
            const long long sec = ms / 1000 % 86400;
            when = {d.y, d.m, d.d, (int)(sec / 3600), (int)(sec / 60 % 60), (int)(sec % 60)};
            if (when.year < 1990) when = {2026, 1, 1, 12, 0, 0};
            o.body = notepad::build(img, when);
            o.name = fileName(img.title, "npad", "Note");
            o.type = "";
            o.creator = obex::fourCC("npad");
            break;
        }
        o.body = memoText(it.note.body);
        o.name = memoName(it.note.body);
        o.type = "text/plain";
        o.creator = obex::fourCC("memo");
        break;
    case Kind::List: {
        std::string text = it.list.name;
        for (const listmath::Item& x : it.list.items)
            text += std::string("\n") + (x.done ? "[x] " : "[ ] ") + listmath::withQty(x.text, x.qty);
        o.body = memoText(text);
        o.name = memoName(it.list.name);
        o.type = "text/plain";
        o.creator = obex::fourCC("memo");
        break;
    }
    default: return false;
    }
    o.description = title(it);
    return true;
}

// Several records in one object, the way a Palm beams a category.
bool toCategoryObject(const std::vector<Item>& items, const std::string& name, obex::Object& o)
{
    o = obex::Object();
    if (items.empty() || (int)items.size() > kMaxItemsPerObject) return false;
    const Kind k = items[0].kind;
    const bool memo = k == Kind::Note || k == Kind::List;
    for (const Item& it : items) {
        const bool itMemo = it.kind == Kind::Note || it.kind == Kind::List;
        if (it.kind == Kind::Note && it.note.scribble) return false;   // Note Pad takes one drawing a beam
        if (memo ? !itMemo : it.kind != k) return false;
    }
    if (items.size() == 1) return toObject(items[0], o);
    if (k == Kind::Event || k == Kind::Task) {   // one vCalendar, every VEVENT / VTODO in it
        const std::string head = "BEGIN:VCALENDAR\r\nVERSION:1.0\r\n", tail = "END:VCALENDAR\r\n";
        o.body = head;
        for (const Item& it : items) {
            const std::string one = k == Kind::Event ? vcalEvent(it.event) : vcalTodo(it.task);
            o.body += one.substr(head.size(), one.size() - head.size() - tail.size());
        }
        o.body += tail;
        o.name = fileName(name, "vcs", k == Kind::Event ? "Events" : "To Do");
        o.type = "text/x-vCalendar";
        o.creator = obex::fourCC("date");
    } else {   // contacts and memos: MIME multipart, a record a part, as Address and Memo Pad write it
        const char* const boundary = "simple boundary";
        o.body = std::string("MIME-Version: 1.0\r\nContent-type: multipart/mixed; boundary=\"") + boundary + "\"\r\n\r\n";
        for (const Item& it : items) {
            obex::Object one;
            if (!toObject(it, one)) return false;
            o.body += std::string("--") + boundary + "\r\nContent-type: " + one.type + "\r\n\r\n" + one.body;
            if (o.body.size() < 2 || o.body.compare(o.body.size() - 2, 2, "\r\n") != 0) o.body += "\r\n";
        }
        o.body += std::string("--") + boundary + "--\r\n";
        o.name = fileName(name, memo ? "txt" : "vcf", memo ? "Memos" : "Contacts");
        o.type = memo ? "text/plain" : "text/x-vCard";
        o.creator = obex::fourCC(memo ? "memo" : "addr");
    }
    o.description = name;
    return o.body.size() <= kMaxItemBytes;
}

// ------------------------------------------------------------------ import
namespace {
struct Line {
    std::string name;                 // upper case
    std::vector<std::string> params;  // upper case, as written ("TYPE=CELL", "CELL", "1"...)
    std::string value;                // decoded to UTF-8
    std::string raw;                  // the value as written
    bool has(const char* p) const
    {
        for (const std::string& x : params) {
            if (x == p) return true;
            // vCard 3.0: TYPE=cell,voice
            const size_t eq = x.find('=');
            if (eq != std::string::npos && x.compare(0, eq, "TYPE") == 0) {
                std::string list = x.substr(eq + 1);
                size_t at = 0;
                while (at <= list.size()) {
                    size_t c = list.find(',', at);
                    if (c == std::string::npos) c = list.size();
                    if (list.compare(at, c - at, p) == 0) return true;
                    at = c + 1;
                }
            }
        }
        return false;
    }
};

std::string upper(std::string s)
{
    for (char& c : s) c = (char)toupper((unsigned char)c);
    return s;
}

std::string decodeText(const std::string& bytes, const std::string& charset, bool v3)
{
    if (charset == "UTF-8") return bytes;
    bool multi = false;
    const bool valid = isValidUtf8(bytes, multi);
    if (charset.empty() && valid && (multi || v3)) return bytes;
    return fromPalmCharset(bytes);
}

// Splits text into logical lines: CRLF/LF ends, folded continuation lines
// (leading space or tab) joined, quoted-printable soft breaks ("=" at the
// end) joined for QP properties.
std::vector<Line> parseLines(const std::string& text, bool v3)
{
    std::vector<std::string> phys;
    size_t at = 0;
    while (at < text.size()) {
        size_t e = text.find('\n', at);
        if (e == std::string::npos) e = text.size();
        std::string l = text.substr(at, e - at);
        if (!l.empty() && l.back() == '\r') l.pop_back();
        phys.push_back(l);
        at = e + 1;
    }
    std::vector<std::string> logical;
    for (size_t i = 0; i < phys.size(); i++) {
        std::string l = phys[i];
        // QP soft line breaks.
        const std::string head = upper(l.substr(0, l.find(':')));
        if (head.find("QUOTED-PRINTABLE") != std::string::npos) {
            while (!l.empty() && l.back() == '=' && i + 1 < phys.size()) { l.pop_back(); l += phys[++i]; }
        }
        if (!l.empty() && (l[0] == ' ' || l[0] == '\t') && !logical.empty()) logical.back() += l.substr(1);
        else logical.push_back(l);
    }
    std::vector<Line> out;
    for (const std::string& l : logical) {
        const size_t colon = l.find(':');
        if (colon == std::string::npos) continue;
        Line ln;
        const std::string key = l.substr(0, colon);
        size_t p = 0;
        std::vector<std::string> parts;
        while (p <= key.size()) {
            size_t s = key.find(';', p);
            if (s == std::string::npos) s = key.size();
            parts.push_back(key.substr(p, s - p));
            p = s + 1;
        }
        ln.name = upper(parts[0]);
        const size_t dot = ln.name.find('.');   // vCard 3.0 groups: item1.TEL
        if (dot != std::string::npos) ln.name = ln.name.substr(dot + 1);
        std::string charset;
        bool qp = false;
        for (size_t k = 1; k < parts.size(); k++) {
            const std::string pu = upper(parts[k]);
            ln.params.push_back(pu);
            if (pu == "QUOTED-PRINTABLE" || pu == "ENCODING=QUOTED-PRINTABLE") qp = true;
            if (pu.compare(0, 8, "CHARSET=") == 0) charset = pu.substr(8);
        }
        ln.raw = l.substr(colon + 1);
        ln.value = decodeText(qp ? qpDecode(ln.raw) : ln.raw, charset, v3);
        out.push_back(ln);
    }
    return out;
}

// vCard/vCalendar text unescaping (\n, \, \; \\), and splitting on ';'.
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
    std::string clean;   // CRLF from quoted-printable to LF
    for (size_t i = 0; i < o.size(); i++) {
        if (o[i] == '\r') { if (i + 1 < o.size() && o[i + 1] == '\n') continue; clean += '\n'; }
        else clean += o[i];
    }
    return clean;
}

std::vector<std::string> split(const std::string& s)
{
    std::vector<std::string> parts(1);
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '\\' && i + 1 < s.size()) { parts.back() += s[i]; parts.back() += s[++i]; }
        else if (s[i] == ';') parts.emplace_back();
        else parts.back() += s[i];
    }
    for (auto& p : parts) p = unescape(p);
    return parts;
}

void appendNote(std::string& notes, const std::string& line)
{
    if (line.empty()) return;
    notes += (notes.empty() ? "" : "\n") + line;
}

bool digitsAt(const std::string& s, size_t at, size_t n)
{
    if (at + n > s.size()) return false;
    for (size_t i = at; i < at + n; i++) if (!isdigit((unsigned char)s[i])) return false;
    return true;
}

// "20261218", "2026-12-18", "20261218T093000", "...Z". Returns packed date
// and minutes (-1 for a date without time), applying `offset` to UTC times.
bool parseWhen(const std::string& v, int offset, int& date, int& minutes)
{
    std::string s;
    for (char c : v) if (c != '-' && c != ':') s += c;
    if (!digitsAt(s, 0, 8)) return false;
    const int y = atoi(s.substr(0, 4).c_str()), m = atoi(s.substr(4, 2).c_str()), d = atoi(s.substr(6, 2).c_str());
    date = date::pack(y, m, d);
    if (!validDate(date)) return false;
    minutes = -1;
    if (s.size() >= 13 && s[8] == 'T' && digitsAt(s, 9, 4)) {
        minutes = atoi(s.substr(9, 2).c_str()) * 60 + atoi(s.substr(11, 2).c_str());
        if (minutes > 24 * 60) return false;
        if (s.find('Z', 9) != std::string::npos) {
            int t = minutes + offset;
            while (t < 0) { t += 24 * 60; date = date::addDays(date, -1); }
            while (t >= 24 * 60 && !(t == 24 * 60 && offset == 0)) { t -= 24 * 60; date = date::addDays(date, 1); }
            minutes = t;
        }
    }
    return true;
}

void contactLine(Contact& c, const Line& l, std::vector<std::string>& extra)
{
    const std::string& n = l.name;
    if (n == "N") {
        auto p = split(l.value);
        c.last = p.size() > 0 ? p[0] : "";
        c.first = p.size() > 1 ? p[1] : "";
        if (p.size() > 2 && !p[2].empty()) c.first += (c.first.empty() ? "" : " ") + p[2];
    } else if (n == "FN") {
        if (c.first.empty() && c.last.empty()) c.first = unescape(l.value);
    } else if (n == "ORG") {
        c.company = split(l.value)[0];
    } else if (n == "TITLE") {
        extra.push_back("Title: " + unescape(l.value));
    } else if (n == "TEL") {
        const std::string v = unescape(l.value);
        if (v.empty()) return;
        std::string* slot = nullptr;
        if (l.has("FAX")) { extra.push_back("Fax: " + v); return; }
        if (l.has("PAGER")) { extra.push_back("Pager: " + v); return; }
        if (l.has("CELL") || l.has("CAR")) slot = &c.mobile;
        else if (l.has("WORK")) slot = &c.work;
        else slot = &c.home;
        if (!slot->empty()) {   // already taken: the next free one, then the note
            if (c.home.empty()) slot = &c.home;
            else if (c.mobile.empty()) slot = &c.mobile;
            else if (c.work.empty()) slot = &c.work;
            else { extra.push_back("Phone: " + v); return; }
        }
        *slot = v;
    } else if (n == "EMAIL") {
        const std::string v = unescape(l.value);
        if (c.email.empty()) c.email = v;
        else extra.push_back("Email: " + v);
    } else if (n == "ADR") {
        auto p = split(l.value);   // pobox; extended; street; city; region; zip; country
        std::string addr;
        auto add = [&](const std::string& s, const char* sep) { if (!s.empty()) addr += (addr.empty() ? "" : sep) + s; };
        for (size_t i = 0; i < 3 && i < p.size(); i++) add(p[i], "\n");
        std::string town;
        if (p.size() > 3) town = p[3];
        if (p.size() > 4 && !p[4].empty()) town += (town.empty() ? "" : ", ") + p[4];
        if (p.size() > 5 && !p[5].empty()) town += (town.empty() ? "" : " ") + p[5];
        add(town, "\n");
        if (p.size() > 6) add(p[6], "\n");
        if (c.address.empty()) c.address = addr;
        else extra.push_back("Address: " + addr);
    } else if (n == "NOTE") {
        appendNote(c.notes, unescape(l.value));
    } else if (n == "BDAY") {
        int d, m;
        std::string v = l.value;
        if (v.compare(0, 2, "--") == 0 && v.size() >= 6) {   // --MM-DD or --MMDD
            std::string s;
            for (char ch : v.substr(2)) if (ch != '-') s += ch;
            if (digitsAt(s, 0, 4)) {
                const int md = date::pack(0, atoi(s.substr(0, 2).c_str()), atoi(s.substr(2, 2).c_str()));
                if (validDate(md, true)) c.birthday = md;
            }
        } else if (parseWhen(v, 0, d, m)) {
            c.birthday = d;
        }
    } else if (n == "X-PALM-CUSTOM" && l.params.size() >= 2) {
        const std::string v = unescape(l.value);
        if (!v.empty()) extra.push_back(l.params[1] + ": " + v);
    }
}

void eventFromLines(const std::vector<Line>& lines, size_t from, size_t to, int offset, std::vector<Item>& out)
{
    Item it;
    it.kind = Kind::Event;
    Event& e = it.event;
    std::string summary, description, attach, extra;
    int sd = 0, sm = -1, ed = 0, em = -1;
    bool haveEnd = false, dateOnly = false;
    for (size_t i = from; i < to; i++) {
        const Line& l = lines[i];
        if (l.name == "DTSTART") {
            if (!parseWhen(l.value, offset, sd, sm)) return;
            dateOnly = sm < 0;
            for (const std::string& p : l.params) if (p == "VALUE=DATE") dateOnly = true;
        } else if (l.name == "DTEND") {
            haveEnd = parseWhen(l.value, offset, ed, em);
        } else if (l.name == "SUMMARY") {
            summary = unescape(l.value);
        } else if (l.name == "DESCRIPTION") {
            description = unescape(l.value);
        } else if (l.name == "ATTACH" || l.name == "NOTE") {
            appendNote(attach, unescape(l.value));
        } else if (l.name == "LOCATION") {
            appendNote(extra, "Location: " + unescape(l.value));
        } else if (l.name == "RRULE") {
            const std::string r = upper(l.value);
            auto interval = [&](size_t at) { return atoi(r.c_str() + at); };
            if (r.compare(0, 2, "MD") == 0) {
                const int n = interval(2);
                if (n == 1) e.repeat = events::Monthly;
                else if (n == 12) e.repeat = events::Yearly;
                else appendNote(extra, "Repeats every " + std::to_string(n) + " months on the Palm");
            } else if (r.compare(0, 2, "MP") == 0) {
                appendNote(extra, "Repeats monthly by weekday on the Palm");
            } else if (r.compare(0, 2, "YM") == 0 || r.compare(0, 2, "YD") == 0) {
                if (interval(2) == 1) e.repeat = events::Yearly;
            } else if (r[0] == 'D') {
                if (interval(1) == 1) e.repeat = events::Daily;
                else appendNote(extra, "Repeats every " + std::to_string(interval(1)) + " days on the Palm");
            } else if (r[0] == 'W') {
                if (interval(1) == 1) e.repeat = events::Weekly;
                else appendNote(extra, "Repeats every " + std::to_string(interval(1)) + " weeks on the Palm");
            } else if (r.compare(0, 5, "FREQ=") == 0) {   // iCalendar-style, simple cases
                if (r.find("INTERVAL=") == std::string::npos || r.find("INTERVAL=1") != std::string::npos) {
                    if (r.find("FREQ=DAILY") != std::string::npos) e.repeat = events::Daily;
                    else if (r.find("FREQ=WEEKLY") != std::string::npos) e.repeat = events::Weekly;
                    else if (r.find("FREQ=MONTHLY") != std::string::npos) e.repeat = events::Monthly;
                    else if (r.find("FREQ=YEARLY") != std::string::npos) e.repeat = events::Yearly;
                }
            }
            const size_t sp = r.rfind(' ');   // an end date instead of "#0"
            if (sp != std::string::npos && digitsAt(r, sp + 1, 8) && e.repeat) {
                appendNote(extra, "Repeats until " + r.substr(sp + 1, 8));
            }
        } else if (l.name == "EXDATE") {
            appendNote(extra, "Some repeats were skipped on the Palm");
        }
    }
    if (!sd) return;
    e.date = sd;
    e.title = !summary.empty() ? summary : description;
    if (!summary.empty()) appendNote(e.notes, description);
    appendNote(e.notes, attach);
    appendNote(e.notes, extra);
    // All day: a date alone, or midnight to midnight / 23:59.
    if (dateOnly || (sm == 0 && haveEnd && ((em == 0 && ed > sd) || em >= 23 * 60 + 59))) {
        e.allDay = true;
        e.start = 9 * 60;
        e.end = 10 * 60;
    } else {
        e.start = sm;
        e.end = haveEnd && ed == sd && em >= sm ? em : haveEnd && ed > sd ? 24 * 60 : std::min(sm + 60, 24 * 60);
    }
    if (sanitize(it)) out.push_back(it);
}

void todoFromLines(const std::vector<Line>& lines, size_t from, size_t to, int offset, std::vector<Item>& out)
{
    Item it;
    it.kind = Kind::Task;
    Task& t = it.task;
    std::string summary, description, attach;
    int completed = 0;
    for (size_t i = from; i < to; i++) {
        const Line& l = lines[i];
        int d, m;
        if (l.name == "DUE" && parseWhen(l.value, offset, d, m)) t.due = d;
        else if (l.name == "SUMMARY") summary = unescape(l.value);
        else if (l.name == "DESCRIPTION") description = unescape(l.value);
        else if (l.name == "ATTACH" || l.name == "NOTE") appendNote(attach, unescape(l.value));
        else if (l.name == "PRIORITY") { const int p = atoi(l.value.c_str()); t.priority = p <= 0 ? 3 : std::min(p, 5); }
        else if (l.name == "STATUS") t.done = upper(l.value).find("COMPLETED") != std::string::npos;
        else if (l.name == "COMPLETED" && parseWhen(l.value, offset, d, m)) { completed = d; t.done = true; }
    }
    t.title = !summary.empty() ? summary : description;
    if (!summary.empty()) appendNote(t.notes, description);
    appendNote(t.notes, attach);
    if (t.done) t.doneOn = completed ? completed : date::today();
    if (sanitize(it)) out.push_back(it);
}

void parseCards(const std::string& text, int offset, std::vector<Item>& out)
{
    bool v3 = text.find("VERSION:3.0") != std::string::npos || text.find("VERSION:4.0") != std::string::npos;
    const std::vector<Line> lines = parseLines(text, v3);
    for (size_t i = 0; i < lines.size() && (int)out.size() < kMaxItemsPerObject; i++) {
        if (lines[i].name != "BEGIN") continue;
        const std::string what = upper(lines[i].value);
        size_t j = i + 1;
        while (j < lines.size() && !(lines[j].name == "END" && upper(lines[j].value) == what)) j++;
        if (what == "VCARD") {
            Item it;
            it.kind = Kind::Contact;
            std::vector<std::string> extra;
            for (size_t k = i + 1; k < j; k++) contactLine(it.contact, lines[k], extra);
            for (const std::string& x : extra) appendNote(it.contact.notes, x);
            if (sanitize(it)) out.push_back(it);
            i = j;
        } else if (what == "VEVENT") {
            eventFromLines(lines, i + 1, j, offset, out);
            i = j;
        } else if (what == "VTODO") {
            todoFromLines(lines, i + 1, j, offset, out);
            i = j;
        }
        // VCALENDAR: its parts are found as the loop goes on.
    }
}

void memoFrom(const std::string& bytes, std::vector<Item>& out)
{
    bool multi = false;
    std::string text = isValidUtf8(bytes, multi) && multi ? bytes : fromPalmCharset(bytes);
    std::string clean;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == '\r') { if (i + 1 < text.size() && text[i + 1] == '\n') continue; clean += '\n'; }
        else clean += text[i];
    }
    while (!clean.empty() && (clean.back() == '\n' || clean.back() == ' ')) clean.pop_back();
    Item it;
    it.kind = Kind::Note;
    it.note.body = clean;
    if (sanitize(it)) out.push_back(it);
}

void sniff(const std::string& text, int offset, std::vector<Item>& out, int depth);

// Palm's "Beam Category": a MIME multipart/mixed body with one record a part.
bool multipart(const std::string& text, int offset, std::vector<Item>& out, int depth)
{
    const std::string up = upper(text.substr(0, std::min<size_t>(text.size(), 400)));
    if (up.find("MIME-VERSION") == std::string::npos || up.find("MULTIPART") == std::string::npos) return false;
    size_t b = up.find("BOUNDARY=");
    if (b == std::string::npos) return false;
    b += 9;
    std::string boundary;
    if (b < text.size() && text[b] == '"') {
        const size_t e = text.find('"', b + 1);
        if (e == std::string::npos) return false;
        boundary = text.substr(b + 1, e - b - 1);
    } else {
        size_t e = b;
        while (e < text.size() && !isspace((unsigned char)text[e]) && text[e] != ';') e++;
        boundary = text.substr(b, e - b);
    }
    if (boundary.empty()) return false;
    const std::string mark = "--" + boundary;
    size_t at = text.find(mark);
    while (at != std::string::npos && (int)out.size() < kMaxItemsPerObject) {
        at += mark.size();
        if (text.compare(at, 2, "--") == 0) break;   // the closing boundary
        const size_t next = text.find(mark, at);
        std::string part = text.substr(at, next == std::string::npos ? std::string::npos : next - at);
        // Skip the part's headers (up to the first blank line).
        size_t body = part.find("\r\n\r\n");
        size_t skip = 4;
        if (body == std::string::npos) { body = part.find("\n\n"); skip = 2; }
        if (body != std::string::npos) part = part.substr(body + skip);
        while (!part.empty() && (part.back() == '\n' || part.back() == '\r')) part.pop_back();
        if (!part.empty()) sniff(part, offset, out, depth + 1);
        at = next;
    }
    return true;
}

void sniff(const std::string& text, int offset, std::vector<Item>& out, int depth)
{
    if (depth > 2) return;
    const std::string up = upper(text.substr(0, std::min<size_t>(text.size(), 600)));
    if (up.find("MIME-VERSION") != std::string::npos && multipart(text, offset, out, depth)) return;
    if (up.find("BEGIN:VCARD") != std::string::npos || up.find("BEGIN:VCALENDAR") != std::string::npos ||
        up.find("BEGIN:VEVENT") != std::string::npos || up.find("BEGIN:VTODO") != std::string::npos) {
        parseCards(text, offset, out);
        return;
    }
    memoFrom(text, out);
}
} // namespace

std::vector<Item> fromText(const std::string& text, int offset)
{
    std::vector<Item> out;
    if (text.size() > kMaxItemBytes) return out;
    sniff(text, offset, out, 0);
    if (out.size() > (size_t)kMaxItemsPerObject) out.resize(kMaxItemsPerObject);
    return out;
}

std::vector<Item> fromObject(const obex::Object& o, int offset, uint32_t inkColor)
{
    // A Note Pad drawing: binary, so it's checked before anything is read as
    // text (it once arrived as a note full of junk). Recognized by its
    // layout, whatever the Palm called it.
    notepad::Image img;
    if (notepad::parse(o.body, img)) {
        std::vector<Item> out;
        Item it;
        it.kind = Kind::Note;
        it.ink = notepad::inkFromImage(img, inkColor);
        if (it.ink.empty() || it.ink.size() > kMaxInkBytes) return out;
        it.note.scribble = true;
        it.note.body = img.title;
        if (sanitize(it)) out.push_back(std::move(it));
        return out;
    }
    // Anything else binary isn't something Folio reads.
    if (o.body.find('\0') != std::string::npos) return {};
    // The content says what it is; the name and type only matter for text
    // that isn't a vCard or vCalendar (a memo, whatever it's called).
    return fromText(o.body, offset);
}

} // namespace palm
} // namespace beam
