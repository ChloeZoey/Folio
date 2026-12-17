// Host-side unit tests for the voice memo file format helpers. Run: tools/test.sh
#include "apps/MemoFormat.hpp"
#include <cstdio>
#include <cstring>
int fails = 0;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
int main() {
    using namespace memofmt;
    // WAV header round trip.
    const std::string h = wavHeader(12345);
    CHECK(h.size() == kWavHeader);
    CHECK(memcmp(h.data(), "RIFF", 4) == 0 && memcmp(h.data() + 8, "WAVEfmt ", 8) == 0);
    uint32_t off = 0, bytes = 0, rate = 0;
    CHECK(parseWav((const uint8_t*)h.data(), h.size(), off, bytes, rate));
    CHECK(off == 44 && bytes == 12345 * 2 && rate == kRate);
    CHECK(getU32((const uint8_t*)h.data() + 4) == 36 + 12345 * 2);
    // An extra chunk before "data" is skipped.
    std::string x = h.substr(0, 36) + std::string("LIST\x04\0\0\0abcd", 12) + h.substr(36);
    CHECK(parseWav((const uint8_t*)x.data(), x.size(), off, bytes, rate) && off == 56 && bytes == 12345 * 2);
    // Not a WAV / stereo is refused.
    CHECK(!parseWav((const uint8_t*)"PKV1abcdabcd", 12, off, bytes, rate));
    std::string st = h;
    st[22] = 2;
    CHECK(!parseWav((const uint8_t*)st.data(), st.size(), off, bytes, rate));
    // Peaks.
    CHECK(peakByte(0) == 0 && peakByte(32768) == 255 && peakByte(40000) == 255);
    CHECK(peakByte(8192) > 120 && peakByte(8192) < 135);   // square-root scale: a quarter is half height
    std::vector<uint8_t> src = {1, 9, 2, 3, 4, 8};
    std::vector<uint8_t> r = resample(src, 3);
    CHECK(r.size() == 3 && r[0] == 9 && r[1] == 3 && r[2] == 8);
    r = resample(src, 12);   // stretched
    CHECK(r.size() == 12 && r[0] == 1 && r[11] == 8);
    CHECK(resample({}, 4) == std::vector<uint8_t>(4, 0));
    CHECK(fromHex(toHex(src)) == src && toHex({0x0f, 0xa0}) == "0fa0");
    CHECK(fromHex("zz").empty());
    CHECK(normalizeGain(0) == 1.0f && normalizeGain(32767) == 1.0f && normalizeGain(100) == 6.0f);
    CHECK(kMaxSamples > 6500000u && kMaxSamples < 6600000u);
    printf(fails ? "memo: %d FAILED\n" : "memo: all passed\n", fails);
    return fails != 0;
}
