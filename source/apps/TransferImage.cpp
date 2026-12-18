#include "apps/TransferImage.hpp"

#include <algorithm>
#include <cmath>

namespace inkimg {

uint32_t crc32(const uint8_t* data, size_t n, uint32_t crc)
{
    static uint32_t table[256];
    static bool ready = false;
    if (!ready) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        ready = true;
    }
    crc = ~crc;
    for (size_t i = 0; i < n; i++) crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

uint32_t adler32(const uint8_t* data, size_t n, uint32_t adler)
{
    uint32_t a = adler & 0xFFFF, b = adler >> 16;
    while (n) {
        const size_t run = std::min<size_t>(n, 5552);   // no overflow before the modulo
        for (size_t i = 0; i < run; i++) {
            a += data[i];
            b += a;
        }
        a %= 65521;
        b %= 65521;
        data += run;
        n -= run;
    }
    return (b << 16) | a;
}

namespace {
void put32(std::string& s, uint32_t v)
{
    s += (char)(v >> 24);
    s += (char)(v >> 16);
    s += (char)(v >> 8);
    s += (char)v;
}

void chunk(std::string& out, const char* type, const std::string& data)
{
    put32(out, (uint32_t)data.size());
    const size_t start = out.size();
    out.append(type, 4);
    out += data;
    put32(out, crc32((const uint8_t*)out.data() + start, out.size() - start));
}
} // namespace

std::string pngIndexed(int w, int h, const std::vector<uint32_t>& palette, const std::vector<uint8_t>& pixels)
{
    std::string out("\x89PNG\r\n\x1a\n", 8);
    std::string ihdr;
    put32(ihdr, (uint32_t)w);
    put32(ihdr, (uint32_t)h);
    ihdr += (char)8;   // bit depth
    ihdr += (char)3;   // indexed color
    ihdr += std::string(3, '\0');   // deflate, adaptive filtering, no interlace
    chunk(out, "IHDR", ihdr);
    std::string plte;
    for (uint32_t c : palette) {
        plte += (char)(c >> 16);
        plte += (char)(c >> 8);
        plte += (char)c;
    }
    chunk(out, "PLTE", plte);

    // The image data: each row is filter 0 then its bytes, in a zlib stream
    // of stored blocks.
    std::string raw;
    raw.reserve((size_t)(w + 1) * h);
    for (int y = 0; y < h; y++) {
        raw += '\0';
        raw.append((const char*)pixels.data() + (size_t)y * w, (size_t)w);
    }
    std::string z;
    z.reserve(raw.size() + raw.size() / 65535 * 5 + 16);
    z += (char)0x78;
    z += (char)0x01;   // 32K window, no dictionary, fastest (FCHECK makes 0x7801 % 31 == 0)
    size_t at = 0;
    do {
        const size_t n = std::min<size_t>(raw.size() - at, 65535);
        const bool last = at + n == raw.size();
        z += (char)(last ? 1 : 0);   // BFINAL, BTYPE 00
        z += (char)(n & 0xFF);
        z += (char)(n >> 8);
        z += (char)(~n & 0xFF);
        z += (char)((~n >> 8) & 0xFF);
        z.append(raw, at, n);
        at += n;
    } while (at < raw.size());
    put32(z, adler32((const uint8_t*)raw.data(), raw.size()));
    std::string().swap(raw);
    chunk(out, "IDAT", z);
    chunk(out, "IEND", "");
    return out;
}

std::string scribblePng(int w, int h, int scale, uint32_t bgRgb, const std::vector<Stroke>& strokes)
{
    scale = std::max(1, std::min(scale, 4));
    const int W = w * scale, H = h * scale;
    std::vector<uint32_t> palette = {bgRgb & 0xFFFFFF};
    std::vector<uint8_t> px((size_t)W * H, 0);
    for (const Stroke& st : strokes) {
        if (st.pts.empty()) continue;
        // Its ink in the palette.
        const uint32_t rgb = st.rgb & 0xFFFFFF;
        size_t ink = std::find(palette.begin(), palette.end(), rgb) - palette.begin();
        if (ink == palette.size()) {
            if (palette.size() < 256) palette.push_back(rgb);
            else ink = 255;
        }
        // Each segment is a capsule: pixels whose centre is within r of it.
        const float r = std::max(0.6f, st.width * 0.5f);
        const size_t n = st.pts.size();
        for (size_t i = 0; i < n; i++) {
            const Point a = st.pts[i == 0 ? 0 : i - 1], b = st.pts[i];
            if (i == 0 && n > 1) continue;   // the first point starts the first segment
            const float ax = (float)a.x, ay = (float)a.y, bx = (float)b.x, by = (float)b.y;
            const float dx = bx - ax, dy = by - ay, len2 = dx * dx + dy * dy;
            const int x0 = std::max(0, (int)std::floor((std::min(ax, bx) - r) * scale));
            const int x1 = std::min(W - 1, (int)std::ceil((std::max(ax, bx) + r) * scale));
            const int y0 = std::max(0, (int)std::floor((std::min(ay, by) - r) * scale));
            const int y1 = std::min(H - 1, (int)std::ceil((std::max(ay, by) + r) * scale));
            for (int y = y0; y <= y1; y++) {
                const float cy = (y + 0.5f) / scale;
                for (int x = x0; x <= x1; x++) {
                    const float cx = (x + 0.5f) / scale;
                    float t = len2 > 0 ? ((cx - ax) * dx + (cy - ay) * dy) / len2 : 0;
                    t = std::max(0.0f, std::min(1.0f, t));
                    const float ex = cx - (ax + t * dx), ey = cy - (ay + t * dy);
                    if (ex * ex + ey * ey <= r * r) px[(size_t)y * W + x] = (uint8_t)ink;
                }
            }
        }
    }
    return pngIndexed(W, H, palette, px);
}

} // namespace inkimg
