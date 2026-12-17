// Host-side checks for the ringtone synthesizer. Run: tools/test.sh
// SYNTHWAV=dir also writes each tone (three loops) as a .wav to listen to.
#include "core/Synth.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
int fails = 0;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static void writeWav(const std::string& path, const std::vector<int16_t>& loop, int loops)
{
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return;
    const uint32_t n = (uint32_t)(loop.size() * loops), bytes = n * 2, rate = synth::kRate, byteRate = rate * 2;
    const uint32_t riff = 36 + bytes, fmtLen = 16;
    const uint16_t pcm = 1, mono = 1, align = 2, bits = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
    fwrite(&fmtLen, 4, 1, f); fwrite(&pcm, 2, 1, f); fwrite(&mono, 2, 1, f); fwrite(&rate, 4, 1, f);
    fwrite(&byteRate, 4, 1, f); fwrite(&align, 2, 1, f); fwrite(&bits, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f);
    for (int i = 0; i < loops; i++) fwrite(loop.data(), 2, loop.size(), f);
    fclose(f);
}

int main() {
    using namespace synth;
    const char* wavDir = getenv("SYNTHWAV");
    CHECK(toneCount() >= 4);
    CHECK(strcmp(toneName(0), "Classic") == 0);
    CHECK(strcmp(toneName(-1), "Classic") == 0 && strcmp(toneName(99), "Classic") == 0);
    CHECK(clampTone(99) == 0 && clampTone(1) == 1);
    for (int t = 0; t < toneCount(); t++) {
        std::vector<int16_t> s = renderTone(t);
        CHECK(s.size() > (size_t)kRate / 2);
        int peak = 0;
        double sum = 0;
        for (int16_t v : s) { peak = std::max(peak, abs((int)v)); sum += (double)v * v; }
        const double rms = sqrt(sum / s.size());
        // Loud but never clipped.
        CHECK(peak > 30000 && peak <= 32000);
        // The loop seam is silent, so repeating it doesn't click.
        int tail = 0;
        for (size_t i = s.size() - kRate / 100; i < s.size(); i++) tail = std::max(tail, abs((int)s[i]));
        CHECK(tail < 300);
        CHECK(abs((int)s[0]) < 300);
        printf("  %-8s %.2f s  peak %5d  rms %5.0f (%.1f dBFS)\n", toneName(t), (double)s.size() / kRate,
               peak, rms, 20 * log10(rms / 32768));
        if (wavDir) writeWav(std::string(wavDir) + "/" + toneName(t) + ".wav", s, 3);
    }
    printf(fails ? "synth: %d FAILED\n" : "synth: all passed\n", fails);
    return fails != 0;
}
