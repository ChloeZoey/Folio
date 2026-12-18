#pragma once
// A scribble as a PNG for the Wi-Fi Transfer download (pure: host-tested in
// tests/import_test.cpp). No image library: the strokes are drawn into an
// 8-bit palette image and written with "stored" (uncompressed) deflate
// blocks, which every PNG reader takes; CRC-32 and Adler-32 are computed
// here. A 320x200 scribble at 2x is about 250 KB.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace inkimg {

struct Point { int x, y; };
struct Stroke {
    uint32_t rgb = 0;   // 0xRRGGBB
    int width = 2;      // pen width in canvas pixels
    std::vector<Point> pts;
};

// Canvas `w` x `h` (the scribble's own pixels) drawn `scale` times bigger
// on `bgRgb`; strokes are round-ended lines of their width. At most 255
// distinct inks (later ones take the last ink's color).
std::string scribblePng(int w, int h, int scale, uint32_t bgRgb, const std::vector<Stroke>& strokes);

// An 8-bit indexed PNG: `pixels` is w*h palette indices, `palette` 0xRRGGBB.
std::string pngIndexed(int w, int h, const std::vector<uint32_t>& palette, const std::vector<uint8_t>& pixels);

uint32_t crc32(const uint8_t* data, size_t n, uint32_t crc = 0);
uint32_t adler32(const uint8_t* data, size_t n, uint32_t adler = 1);

} // namespace inkimg
