#include "beam/MiniJson.hpp"

#include <cstdlib>
#include <cstring>

namespace beam {
namespace mj {

const Value* Value::get(const char* key) const
{
    if (type != Obj) return nullptr;
    for (const auto& kv : obj)
        if (kv.first == key) return &kv.second;
    return nullptr;
}

std::string Value::str(const char* key, const char* def) const
{
    const Value* v = get(key);
    return v && v->type == Str ? v->s : std::string(def);
}

long long Value::num(const char* key, long long def) const
{
    const Value* v = get(key);
    if (!v) return def;
    if (v->type == Num) return v->n;
    if (v->type == Bool) return v->b ? 1 : 0;
    return def;
}

bool Value::boolean(const char* key, bool def) const
{
    const Value* v = get(key);
    if (!v) return def;
    if (v->type == Bool) return v->b;
    if (v->type == Num) return v->n != 0;
    return def;
}

namespace {

void putUtf8(std::string& o, unsigned cp)
{
    if (cp < 0x80) o += (char)cp;
    else if (cp < 0x800) { o += (char)(0xC0 | cp >> 6); o += (char)(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { o += (char)(0xE0 | cp >> 12); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
    else { o += (char)(0xF0 | cp >> 18); o += (char)(0x80 | ((cp >> 12) & 0x3F)); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
}

struct Parser {
    const std::string& t;
    const Limits& lim;
    size_t i = 0;
    size_t elements = 0;

    void ws() { while (i < t.size() && (t[i] == ' ' || t[i] == '\t' || t[i] == '\n' || t[i] == '\r')) i++; }

    bool hex4(unsigned& v)
    {
        if (i + 4 > t.size()) return false;
        v = 0;
        for (int k = 0; k < 4; k++) {
            const char c = t[i++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= (unsigned)(c - '0');
            else if (c >= 'a' && c <= 'f') v |= (unsigned)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= (unsigned)(c - 'A' + 10);
            else return false;
        }
        return true;
    }

    bool string(std::string& out)
    {
        if (i >= t.size() || t[i] != '"') return false;
        i++;
        while (i < t.size()) {
            const unsigned char c = (unsigned char)t[i++];
            if (c == '"') return true;
            if (c < 0x20) return false;
            if (c != '\\') { out += (char)c; continue; }
            if (i >= t.size()) return false;
            const char e = t[i++];
            switch (e) {
            case '"': out += '"'; break;
            case '\\': out += '\\'; break;
            case '/': out += '/'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': {
                unsigned cp;
                if (!hex4(cp)) return false;
                if (cp >= 0xD800 && cp < 0xDC00) {   // a surrogate pair
                    unsigned lo;
                    if (i + 2 > t.size() || t[i] != '\\' || t[i + 1] != 'u') return false;
                    i += 2;
                    if (!hex4(lo) || lo < 0xDC00 || lo > 0xDFFF) return false;
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                } else if (cp >= 0xDC00 && cp < 0xE000) {
                    return false;
                }
                if (cp == 0) cp = 0xFFFD;   // no NULs inside strings
                putUtf8(out, cp);
                break;
            }
            default: return false;
            }
        }
        return false;
    }

    bool value(Value& v, int depth)
    {
        if (depth > lim.maxDepth || ++elements > lim.maxElements) return false;
        ws();
        if (i >= t.size()) return false;
        const char c = t[i];
        if (c == '{') {
            i++;
            v.type = Value::Obj;
            ws();
            if (i < t.size() && t[i] == '}') { i++; return true; }
            for (;;) {
                ws();
                std::string key;
                if (!string(key)) return false;
                ws();
                if (i >= t.size() || t[i] != ':') return false;
                i++;
                v.obj.emplace_back(std::move(key), Value());
                if (!value(v.obj.back().second, depth + 1)) return false;
                ws();
                if (i < t.size() && t[i] == ',') { i++; continue; }
                if (i < t.size() && t[i] == '}') { i++; return true; }
                return false;
            }
        }
        if (c == '[') {
            i++;
            v.type = Value::Arr;
            ws();
            if (i < t.size() && t[i] == ']') { i++; return true; }
            for (;;) {
                v.arr.emplace_back();
                if (!value(v.arr.back(), depth + 1)) return false;
                ws();
                if (i < t.size() && t[i] == ',') { i++; continue; }
                if (i < t.size() && t[i] == ']') { i++; return true; }
                return false;
            }
        }
        if (c == '"') { v.type = Value::Str; return string(v.s); }
        if (t.compare(i, 4, "true") == 0) { i += 4; v.type = Value::Bool; v.b = true; return true; }
        if (t.compare(i, 5, "false") == 0) { i += 5; v.type = Value::Bool; v.b = false; return true; }
        if (t.compare(i, 4, "null") == 0) { i += 4; v.type = Value::Null; return true; }
        if (c == '-' || (c >= '0' && c <= '9')) {
            const size_t start = i;
            if (t[i] == '-') i++;
            size_t digits = 0;
            while (i < t.size() && t[i] >= '0' && t[i] <= '9') { i++; digits++; }
            if (!digits || digits > 18) return false;
            const std::string intPart = t.substr(start, i - start);
            if (i < t.size() && t[i] == '.') {
                i++;
                if (i >= t.size() || t[i] < '0' || t[i] > '9') return false;
                while (i < t.size() && t[i] >= '0' && t[i] <= '9') i++;
            }
            if (i < t.size() && (t[i] == 'e' || t[i] == 'E')) return false;   // never written by Folio
            v.type = Value::Num;
            v.n = strtoll(intPart.c_str(), nullptr, 10);
            return true;
        }
        return false;
    }
};

} // namespace

bool parse(const std::string& text, Value& out, const Limits& limits)
{
    if (text.size() > limits.maxBytes) return false;
    Parser p{text, limits};
    out = Value();
    if (!p.value(out, 0)) return false;
    p.ws();
    return p.i == text.size();
}

std::string quote(const std::string& s)
{
    std::string o = "\"";
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = (unsigned char)s[i];
        // Validate the UTF-8 sequence; bad bytes become U+FFFD.
        int len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        bool ok = len > 0 && i + len <= s.size();
        for (int k = 1; ok && k < len; k++) ok = ((unsigned char)s[i + k] & 0xC0) == 0x80;
        if (!ok) { o += "\xEF\xBF\xBD"; i++; continue; }
        if (len > 1) { o.append(s, i, len); i += len; continue; }
        i++;
        switch (c) {
        case '"': o += "\\\""; break;
        case '\\': o += "\\\\"; break;
        case '\n': o += "\\n"; break;
        case '\r': o += "\\r"; break;
        case '\t': o += "\\t"; break;
        default:
            if (c < 0x20) {
                char b[8];
                static const char* hx = "0123456789abcdef";
                b[0] = '\\'; b[1] = 'u'; b[2] = '0'; b[3] = '0'; b[4] = hx[c >> 4]; b[5] = hx[c & 15]; b[6] = 0;
                o += b;
            } else {
                o += (char)c;
            }
        }
    }
    return o + "\"";
}

void ObjWriter::sep(const char* key)
{
    if (!body_.empty()) body_ += ",";
    body_ += quote(key) + ":";
}
ObjWriter& ObjWriter::add(const char* key, const std::string& v) { sep(key); body_ += quote(v); return *this; }
ObjWriter& ObjWriter::add(const char* key, long long v) { sep(key); body_ += std::to_string(v); return *this; }
ObjWriter& ObjWriter::add(const char* key, bool v) { sep(key); body_ += v ? "true" : "false"; return *this; }
ObjWriter& ObjWriter::raw(const char* key, const std::string& json) { sep(key); body_ += json; return *this; }

} // namespace mj
} // namespace beam
