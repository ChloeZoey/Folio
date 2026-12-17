#include "apps/MemoFormat.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace memofmt {

void putU32(uint8_t* p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

uint32_t getU32(const uint8_t* p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

namespace {
void putU16(uint8_t* p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}
uint16_t getU16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
}

std::string wavHeader(uint32_t samples, uint32_t rate)
{
    uint8_t h[kWavHeader];
    const uint32_t bytes = samples * 2;
    memcpy(h, "RIFF", 4);
    putU32(h + 4, 36 + bytes);
    memcpy(h + 8, "WAVEfmt ", 8);
    putU32(h + 16, 16);           // fmt chunk size
    putU16(h + 20, 1);            // PCM
    putU16(h + 22, 1);            // mono
    putU32(h + 24, rate);
    putU32(h + 28, rate * 2);     // bytes per second
    putU16(h + 32, 2);            // block align
    putU16(h + 34, 16);           // bits per sample
    memcpy(h + 36, "data", 4);
    putU32(h + 40, bytes);
    return std::string((const char*)h, sizeof h);
}

bool parseWav(const uint8_t* head, size_t len, uint32_t& dataOffset, uint32_t& dataBytes, uint32_t& rate)
{
    if (len < 12 || memcmp(head, "RIFF", 4) != 0 || memcmp(head + 8, "WAVE", 4) != 0) return false;
    bool fmtOk = false;
    size_t pos = 12;
    while (pos + 8 <= len) {
        const uint32_t size = getU32(head + pos + 4);
        if (memcmp(head + pos, "fmt ", 4) == 0) {
            if (size < 16 || pos + 8 + 16 > len) return false;
            const uint8_t* f = head + pos + 8;
            // Only what PocketOS writes: mono 16-bit PCM.
            if (getU16(f) != 1 || getU16(f + 2) != 1 || getU16(f + 14) != 16) return false;
            rate = getU32(f + 4);
            fmtOk = true;
        } else if (memcmp(head + pos, "data", 4) == 0) {
            if (!fmtOk) return false;
            dataOffset = (uint32_t)(pos + 8);
            dataBytes = size & ~1u;
            return true;
        }
        pos += 8 + size + (size & 1);
    }
    return false;
}

uint8_t peakByte(int absPeak)
{
    if (absPeak <= 0) return 0;
    const float v = sqrtf(std::min(1.0f, absPeak / 32768.0f)) * 255.0f + 0.5f;
    return (uint8_t)std::min(255.0f, v);
}

std::vector<uint8_t> resample(const std::vector<uint8_t>& src, size_t n)
{
    std::vector<uint8_t> out(n, 0);
    if (src.empty() || n == 0) return out;
    for (size_t i = 0; i < n; i++) {
        size_t a = i * src.size() / n, b = (i + 1) * src.size() / n;
        if (b <= a) b = a + 1;
        uint8_t m = 0;
        for (size_t k = a; k < b && k < src.size(); k++) m = std::max(m, src[k]);
        out[i] = m;
    }
    return out;
}

std::string toHex(const std::vector<uint8_t>& v)
{
    static const char* const kDigits = "0123456789abcdef";
    std::string s;
    s.reserve(v.size() * 2);
    for (uint8_t b : v) { s += kDigits[b >> 4]; s += kDigits[b & 15]; }
    return s;
}

std::vector<uint8_t> fromHex(const std::string& s)
{
    auto nib = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    std::vector<uint8_t> out;
    for (size_t i = 0; i + 1 < s.size(); i += 2) {
        const int hi = nib(s[i]), lo = nib(s[i + 1]);
        if (hi < 0 || lo < 0) return {};
        out.push_back((uint8_t)(hi << 4 | lo));
    }
    return out;
}

float normalizeGain(int absPeak)
{
    if (absPeak <= 0) return 1.0f;
    return std::max(1.0f, std::min(6.0f, 29500.0f / (float)absPeak));
}

} // namespace memofmt
