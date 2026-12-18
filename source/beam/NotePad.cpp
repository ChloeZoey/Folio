#include "beam/NotePad.hpp"

#include <algorithm>
#include <cmath>

namespace beam {
namespace notepad {

namespace {
constexpr size_t kMaxPixels = 1u << 20;   // a picture far bigger than any Palm's

// The two body fields not otherwise understood, as the last record read from
// a Palm had them, so what Folio sends looks the same. Until one arrives:
// bodyLen counts the five fields after it plus the data, unknown is 1.
uint32_t gBodyExtra = 20, gUnknown = 1;
// The picture height of the last Note Pad note read (Note Pad's page), so a
// scribble goes back the same size. 100 rows (half a scribble page) until then.
int gPalmH = 100;

// Picture -> page scale and left margin for a picture of w x h.
float pageScale(int w, int h) { return std::min({2.0f, (float)kPageW / w, (float)kPageH / h}); }

uint16_t be16(const std::string& s, size_t i) { return (uint16_t)((uint8_t)s[i] << 8 | (uint8_t)s[i + 1]); }
uint32_t be32(const std::string& s, size_t i) { return (uint32_t)be16(s, i) << 16 | be16(s, i + 2); }
void put16(std::string& s, uint32_t v) { s += (char)(v >> 8 & 0xFF); s += (char)(v & 0xFF); }
void put32(std::string& s, uint32_t v) { put16(s, v >> 16); put16(s, v & 0xFFFF); }

// Palm text is Windows-1252; Latin-1 covers what a note title will hold.
std::string toUtf8(const std::string& in)
{
    std::string o;
    for (unsigned char c : in) {
        if (c < 0x20) continue;
        if (c < 0x80) o += (char)c;
        else { o += (char)(0xC0 | c >> 6); o += (char)(0x80 | (c & 0x3F)); }
    }
    return o;
}

std::string toPalm(const std::string& in)
{
    std::string o;
    for (size_t i = 0; i < in.size() && o.size() < 64;) {
        const unsigned char c = (unsigned char)in[i];
        if (c < 0x80) { if (c >= 0x20) o += (char)c; i++; continue; }
        size_t len = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2;
        uint32_t cp = c & (len == 2 ? 0x1F : len == 3 ? 0x0F : 0x07);
        for (size_t k = 1; k < len && i + k < in.size(); k++) cp = cp << 6 | ((unsigned char)in[i + k] & 0x3F);
        o += cp < 0x100 ? (char)cp : '?';
        i += len;
    }
    return o;
}

bool fail(std::string* why, const char* w)
{
    if (why) *why = w;
    return false;
}

void setPixel(Image& img, int x, int y)
{
    if (x < 0 || y < 0 || x >= img.width || y >= img.height) return;
    img.bits[(size_t)y * img.rowBytes + x / 8] |= (uint8_t)(0x80 >> (x & 7));
}

// A round pen of radius r (pixels) at (cx, cy).
void dab(Image& img, float cx, float cy, float r)
{
    if (r <= 0.75f) { setPixel(img, (int)std::floor(cx), (int)std::floor(cy)); return; }
    const int x0 = (int)std::floor(cx - r), x1 = (int)std::ceil(cx + r);
    const int y0 = (int)std::floor(cy - r), y1 = (int)std::ceil(cy + r);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            const float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
            if (dx * dx + dy * dy <= r * r) setPixel(img, x, y);
        }
}
} // namespace

bool parse(const std::string& rec, Image& out, std::string* why)
{
    out = Image();
    if (rec.size() < 30) return fail(why, "too short for a Note Pad record");
    size_t i = 0;
    int f[7];
    for (int k = 0; k < 7; k++) f[k] = be16(rec, i + 2 * k);
    // The created date must look like one: this is what tells a Note Pad
    // record from anything else a Palm might send.
    if (f[0] > 59 || f[1] > 59 || f[2] > 23 || f[3] < 1 || f[3] > 31 || f[4] < 1 || f[4] > 12 || f[5] < 1900 ||
        f[5] > 2200)
        return fail(why, "no Note Pad date");
    out.created = {f[5], f[4], f[3], f[2], f[1], f[0]};
    i = 28;
    const uint16_t flags = be16(rec, i);
    i += 2;
    if (flags & ~0x07) return fail(why, "unknown Note Pad flags");
    if (!(flags & 0x01)) return fail(why, "a Note Pad note without a picture");
    if (flags & 0x04) i += 14;
    if (flags & 0x02) {
        const size_t end = rec.find('\0', i);
        if (end == std::string::npos || end - i > 256) return fail(why, "a broken Note Pad title");
        out.title = toUtf8(rec.substr(i, end - i));
        i = end + 1;
        if (i & 1) i++;   // padded to an even length (the record starts even)
    }
    if (i + 24 > rec.size()) return fail(why, "a Note Pad record cut short");
    const uint32_t bodyLen = be32(rec, i), width = be32(rec, i + 4), height = be32(rec, i + 8);
    const uint32_t unknown = be32(rec, i + 12), type = be32(rec, i + 16), dataLen = be32(rec, i + 20);
    i += 24;
    if (width < 1 || width > 1024 || height < 1 || height > 2048) return fail(why, "an odd Note Pad picture size");
    if (type == 2) return fail(why, "a Palm OS 5 Note Pad picture (PNG), which Folio can't read yet");
    if (type > 1) return fail(why, "an unknown Note Pad picture type");
    if (dataLen > rec.size() - i) return fail(why, "a Note Pad picture cut short");

    std::vector<uint8_t> bytes;
    if (type == 0) {
        bytes.assign(rec.begin() + (long)i, rec.begin() + (long)(i + dataLen));
    } else {
        for (size_t k = 0; k + 1 < dataLen; k += 2) {
            const uint8_t n = (uint8_t)rec[i + k], b = (uint8_t)rec[i + k + 1];
            if (bytes.size() + n > kMaxPixels / 8) return fail(why, "a Note Pad picture too big");
            bytes.insert(bytes.end(), n, b);
        }
    }
    // Rows are whole 16-bit words; if the data says otherwise, believe it.
    const size_t want = (size_t)((width + 15) / 16 * 2);
    size_t rowBytes = want;
    if (bytes.size() < want * height) {
        if (bytes.size() % height == 0 && bytes.size() / height >= (width + 7) / 8) rowBytes = bytes.size() / height;
        else return fail(why, "a Note Pad picture of the wrong size");
    }
    out.width = (int)width;
    out.height = (int)height;
    out.rowBytes = (int)rowBytes;
    bytes.resize(rowBytes * height);
    out.bits = std::move(bytes);
    if (bodyLen >= dataLen && bodyLen - dataLen <= 64) gBodyExtra = bodyLen - dataLen;
    gUnknown = unknown;
    if (width >= 140 && width <= 160 && height >= 40 && height <= 400) gPalmH = (int)height;
    return true;
}

std::string build(const Image& img, const Stamp& when)
{
    std::string r;
    const int d[7] = {when.sec, when.min, when.hour, when.day, when.month, when.year, 0};
    for (int k = 0; k < 2; k++)
        for (int v : d) put16(r, (uint32_t)v);
    put16(r, 0x03);   // a picture and a name
    std::string name = toPalm(img.title);
    r += name;
    r += '\0';
    if ((name.size() + 1) & 1) r += '\0';

    std::string data;   // (count, byte) pairs
    const size_t total = (size_t)img.rowBytes * img.height;
    for (size_t k = 0; k < total;) {
        const uint8_t b = img.bits[k];
        size_t n = 1;
        while (k + n < total && n < 255 && img.bits[k + n] == b) n++;
        data += (char)n;
        data += (char)b;
        k += n;
    }
    put32(r, gBodyExtra + (uint32_t)data.size());
    put32(r, (uint32_t)img.width);
    put32(r, (uint32_t)img.height);
    put32(r, gUnknown);
    put32(r, 1);
    put32(r, (uint32_t)data.size());
    r += data;
    return r;
}

std::string inkFromImage(const Image& img, uint32_t color)
{
    if (img.width <= 0 || img.height <= 0) return "";
    // As big as the page allows, up to twice the Palm's size (pixel for pixel
    // on the 3DS's screen at 2x).
    const float s = pageScale(img.width, img.height);
    const float ox = (kPageW - img.width * s) * 0.5f;
    const uint8_t pen = (uint8_t)std::max(1.0f, std::round(s));
    std::string body;
    int strokes = 0;
    for (int y = 0; y < img.height && strokes < 65535; y++) {
        const int16_t py = (int16_t)std::lround((y + 0.5f) * s);
        for (int x = 0; x < img.width && strokes < 65535;) {
            if (!img.black(x, y)) { x++; continue; }
            int e = x;
            while (e + 1 < img.width && img.black(e + 1, y)) e++;
            const int16_t ax = (int16_t)std::lround(ox + (x + 0.5f) * s), bx = (int16_t)std::lround(ox + (e + 0.5f) * s);
            body += (char)(color & 0xFF); body += (char)(color >> 8 & 0xFF);
            body += (char)(color >> 16 & 0xFF); body += (char)(color >> 24 & 0xFF);
            body += (char)pen;
            const int n = ax == bx ? 1 : 2;
            body += (char)n; body += '\0';
            auto pt = [&](int16_t px) {
                body += (char)(px & 0xFF); body += (char)((uint16_t)px >> 8);
                body += (char)(py & 0xFF); body += (char)((uint16_t)py >> 8);
            };
            pt(ax);
            if (n == 2) pt(bx);
            strokes++;
            x = e + 1;
        }
    }
    if (!strokes) return "";
    std::string ink = "SCB2";
    ink += (char)1;   // a white page, like the Palm's screen
    ink += (char)(strokes & 0xFF);
    ink += (char)(strokes >> 8);
    return ink + body;
}

bool imageFromInk(const std::string& d, Image& out)
{
    out = Image();
    size_t i = 4;
    auto need = [&](size_t n) { return i + n <= d.size(); };
    auto get16 = [&]() { const uint16_t v = (uint16_t)((uint8_t)d[i] | (uint8_t)d[i + 1] << 8); i += 2; return v; };
    if (d.size() < 6) return false;
    if (d.compare(0, 4, "SCB2") == 0) i++;
    else if (d.compare(0, 4, "SCB1") != 0) return false;
    if (!need(2)) return false;
    const int count = get16();
    // The exact reverse of inkFromImage for a Note Pad picture (2x, centered),
    // so a Palm drawing goes there and back unchanged. A 3DS scribble loses
    // the 8 pixels at each side that are wider than the Palm's picture.
    const float fwd = pageScale(kPalmW, gPalmH), s = 1.0f / fwd, ox = (kPageW - kPalmW * fwd) * 0.5f;
    out.width = kPalmW;
    out.height = gPalmH;
    out.rowBytes = (kPalmW + 15) / 16 * 2;
    out.bits.assign((size_t)out.rowBytes * out.height, 0);
    int drawn = 0;
    for (int k = 0; k < count; k++) {
        if (!need(7)) return false;
        i += 4;   // color: anything drawn is black on a Palm
        const float r = std::max(0.5f, (uint8_t)d[i++] * s * 0.5f);
        const int n = get16();
        if (!need((size_t)n * 4)) return false;
        float px = 0, py = 0;
        for (int p = 0; p < n; p++) {
            const float x = ((int16_t)get16() - ox) * s, y = (int16_t)get16() * s;
            if (p == 0) {
                dab(out, x, y, r);
            } else {
                const float len = std::hypot(x - px, y - py);
                const int steps = std::max(1, (int)std::ceil(len / 0.4f));
                for (int t = 1; t <= steps; t++) dab(out, px + (x - px) * t / steps, py + (y - py) * t / steps, r);
            }
            px = x;
            py = y;
        }
        drawn++;
    }
    return drawn > 0;
}

} // namespace notepad
} // namespace beam
