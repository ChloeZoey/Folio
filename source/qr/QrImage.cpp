#include "qr/QrImage.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "third_party/quirc/quirc.h"

#ifdef __3DS__
#include <mbedtls/platform_util.h>
#endif

namespace qrimg {

void wipeBytes(void* p, size_t n)
{
    if (!p || !n) return;
#ifdef __3DS__
    mbedtls_platform_zeroize(p, n);
#else
    volatile uint8_t* v = (volatile uint8_t*)p;
    while (n--) *v++ = 0;
#endif
}

void wipe(std::string& s)
{
    if (!s.empty()) wipeBytes(&s[0], s.size());
    s.clear();
}

void toGray(const uint16_t* src, int stride, Rect c, int factor, uint8_t* out)
{
    // Luma from RGB565: (77 R + 150 G + 29 B) / 256 on 8-bit channels.
    auto luma = [](uint16_t p) {
        const int r = (p >> 11) & 0x1F, g = (p >> 5) & 0x3F, b = p & 0x1F;
        return (r * 8 * 77 + g * 4 * 150 + b * 8 * 29) >> 8;
    };
    if (factor <= 1) {
        for (int y = 0; y < c.h; y++) {
            const uint16_t* row = src + (size_t)(c.y + y) * stride + c.x;
            for (int x = 0; x < c.w; x++) *out++ = (uint8_t)luma(row[x]);
        }
        return;
    }
    const int ow = c.w / 2, oh = c.h / 2;
    for (int y = 0; y < oh; y++) {
        const uint16_t* r0 = src + (size_t)(c.y + 2 * y) * stride + c.x;
        const uint16_t* r1 = r0 + stride;
        for (int x = 0; x < ow; x++)
            *out++ = (uint8_t)((luma(r0[2 * x]) + luma(r0[2 * x + 1]) + luma(r1[2 * x]) + luma(r1[2 * x + 1])) >> 2);
    }
}

size_t evenLightScratch(int w, int h) { return (size_t)((w + 7) / 8) * ((h + 7) / 8); }

void evenLight(uint8_t* img, int w, int h, int* blocks)
{
    // ZXing's hybrid binarizer: the image in 8x8 blocks; each block's mean
    // (or, for a flat block, a guess that it's background) and the 5x5 blocks
    // around it give the threshold for its pixels.
    constexpr int kBlock = 8, kMinRange = 24;
    const int bw = (w + kBlock - 1) / kBlock, bh = (h + kBlock - 1) / kBlock;
    for (int by = 0; by < bh; by++)
        for (int bx = 0; bx < bw; bx++) {
            const int x0 = std::min(bx * kBlock, w - kBlock), y0 = std::min(by * kBlock, h - kBlock);
            int sum = 0, lo = 255, hi = 0;
            for (int y = 0; y < kBlock; y++) {
                const uint8_t* row = img + (size_t)(std::max(0, y0) + y) * w + std::max(0, x0);
                for (int x = 0; x < kBlock; x++) {
                    const int v = row[x];
                    sum += v;
                    lo = std::min(lo, v);
                    hi = std::max(hi, v);
                }
            }
            int avg = sum / (kBlock * kBlock);
            if (hi - lo <= kMinRange) {
                // Flat: most likely background. Half its minimum, unless the
                // blocks before it say it sits in something darker.
                avg = lo / 2;
                if (by > 0 && bx > 0) {
                    const int around = (blocks[(by - 1) * bw + bx] + 2 * blocks[by * bw + bx - 1] +
                                        blocks[(by - 1) * bw + bx - 1]) / 4;
                    if (lo < around) avg = around;
                }
            }
            blocks[by * bw + bx] = avg;
        }
    for (int by = 0; by < bh; by++) {
        const int cy = std::clamp(by, 2, std::max(2, bh - 3));
        for (int bx = 0; bx < bw; bx++) {
            const int cx = std::clamp(bx, 2, std::max(2, bw - 3));
            int sum = 0, n = 0;
            for (int dy = -2; dy <= 2; dy++)
                for (int dx = -2; dx <= 2; dx++) {
                    const int yy = cy + dy, xx = cx + dx;
                    if (yy < 0 || xx < 0 || yy >= bh || xx >= bw) continue;
                    sum += blocks[yy * bw + xx];
                    n++;
                }
            const int threshold = n ? sum / n : 128;
            // Pixels of this block (blocks overlap at the right and bottom edges; done once each).
            for (int y = by * kBlock; y < std::min(h, (by + 1) * kBlock); y++) {
                uint8_t* row = img + (size_t)y * w;
                for (int x = bx * kBlock; x < std::min(w, (bx + 1) * kBlock); x++) row[x] = row[x] <= threshold ? 0 : 255;
            }
        }
    }
}

Decoder::~Decoder()
{
    if (q_) {
        wipeBytes(quirc_begin(q_, nullptr, nullptr), (size_t)w_ * h_);
        quirc_destroy(q_);
    }
    if (code_) { wipeBytes(code_, sizeof *code_); free(code_); }
    if (data_) { wipeBytes(data_, sizeof *data_); free(data_); }
}

bool Decoder::init(int w, int h)
{
    if (q_ && w == w_ && h == h_) return true;
    if (!q_) q_ = quirc_new();
    if (!code_) code_ = (quirc_code*)calloc(1, sizeof(quirc_code));
    if (!data_) data_ = (quirc_data*)calloc(1, sizeof(quirc_data));
    if (!q_ || !code_ || !data_ || quirc_resize(q_, w, h) < 0) return false;
    w_ = w;
    h_ = h;
    return true;
}

uint8_t* Decoder::image() { return q_ ? quirc_begin(q_, nullptr, nullptr) : nullptr; }

bool Decoder::decode(Result& out)
{
    if (!q_) return false;
    quirc_end(q_);
    bool found = false;
    const int n = quirc_count(q_);
    for (int i = 0; i < n && !found; i++) {
        quirc_extract(q_, i, code_);
        quirc_decode_error_t err = quirc_decode(code_, data_);
        if (err == QUIRC_ERROR_DATA_ECC || err == QUIRC_ERROR_FORMAT_ECC) {   // maybe seen in a mirror
            quirc_flip(code_);
            err = quirc_decode(code_, data_);
        }
        if (err == QUIRC_SUCCESS && data_->payload_len > 0) {
            wipe(out.payload);
            out.payload.assign((const char*)data_->payload, (size_t)data_->payload_len);
            out.eci = data_->eci;
            out.version = data_->version;
            found = true;
        }
    }
    // The grey image, then quirc's pixel labels: a thresholded copy of the
    // image it keeps apart from it (16-bit with QUIRC_MAX_REGIONS 1024) and
    // has no call to clear. Thresholding an all-black image again turns
    // every label white.
    uint8_t* img = quirc_begin(q_, nullptr, nullptr);
    wipeBytes(img, (size_t)w_ * h_);
    quirc_end(q_);
    quirc_begin(q_, nullptr, nullptr);   // forget the (empty) result
    wipeBytes(code_, sizeof *code_);
    wipeBytes(data_, sizeof *data_);
    return found;
}

#if defined(__GNUC__)
__attribute__((noinline))
#endif
void Decoder::scrubStack()
{
    volatile uint8_t pad[24 * 1024];
    wipeBytes((void*)pad, sizeof pad);
}

// ------------------------------------------------------------- test frames

void renderScene(const std::vector<uint8_t>& modules, int size, const Scene& s, uint16_t* frame, int w, int h)
{
    unsigned rng = s.seed * 2654435761u + 1;
    auto rnd = [&]() { rng = rng * 1103515245u + 12345u; return (int)((rng >> 16) & 0x7FFF); };
    const float ca = std::cos(s.angle), sa = std::sin(s.angle);
    const float half = (size + 8) * s.module * 0.5f;   // paper: the code and a 4-module quiet zone
    std::vector<int> lum((size_t)w * h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int sum = 0;
            for (int sy = 0; sy < 2; sy++)
                for (int sx = 0; sx < 2; sx++) {
                    // Into the code's frame: undo rotation, then the tilt.
                    const float px = x + 0.25f + 0.5f * sx - s.cx, py = y + 0.25f + 0.5f * sy - s.cy;
                    float u = ca * px + sa * py, v = -sa * px + ca * py;
                    // A perspective view (a homography, as a camera sees a page): rows
                    // further up are further away.
                    const float k = 1.0f - s.tilt * (v / half) * 0.5f;
                    if (k > 0.05f) { u /= k; v /= k; }
                    int val = s.background;
                    if (std::fabs(u) < half && std::fabs(v) < half) {
                        const int mx = (int)std::floor((u + half) / s.module) - 4;
                        const int my = (int)std::floor((v + half) / s.module) - 4;
                        const bool ink = mx >= 0 && my >= 0 && mx < size && my < size && modules[(size_t)my * size + mx];
                        val = ink ? s.dark : s.light;
                    }
                    sum += val;
                }
            float v = sum / 4.0f;
            v *= 1.0f - s.shade * (float)x / (float)w;   // light falling off to the right
            lum[(size_t)y * w + x] = (int)v;
        }
    for (int pass = 0; pass < s.blur; pass++) {
        std::vector<int> b(lum.size());
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                int t = 0, c = 0;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++) {
                        const int xx = x + dx, yy = y + dy;
                        if (xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
                        t += lum[(size_t)yy * w + xx];
                        c++;
                    }
                b[(size_t)y * w + x] = t / c;
            }
        lum.swap(b);
    }
    for (size_t i = 0; i < lum.size(); i++) {
        int v = lum[i] + (s.noise ? rnd() % (2 * s.noise + 1) - s.noise : 0);
        v = std::clamp(v, 0, 255);
        // A slightly warm grey, as a camera would see paper.
        const int r = std::min(255, v + 6), g = v, b = std::max(0, v - 8);
        frame[i] = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
    }
}

} // namespace qrimg
