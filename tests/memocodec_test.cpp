// Host-side tests for compressed voice memos (apps/MemoCodec: the 11/10
// resampler, the Ogg Opus writer and reader, seeking, damaged files; and
// MemoClip filled out of order, the way memos::Loader decodes while playing).
// Run: tools/test.sh (links the PC's libopus). `memocodec_test --bench`
// times a minute of speech-like audio; `--write <file>` saves a sample .opus.
#include "apps/MemoCodec.hpp"
#include "apps/MemoFormat.hpp"
#include "apps/MemoStore.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace memocodec;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

namespace {
constexpr double kMic = 10909.5;

// Speech-like audio at the mic's rate: a glottal pulse train (pitch gliding
// 90-210 Hz) through three moving formants, syllables, pauses between
// "words" and short noise bursts for fricatives.
std::vector<int16_t> speech(size_t n, unsigned seed = 1)
{
    std::vector<int16_t> o(n);
    double ph = 0, y1[3] = {0, 0, 0}, y2[3] = {0, 0, 0};
    unsigned s = seed;
    for (size_t i = 0; i < n; i++) {
        const double t = i / kMic;
        const double f0 = 140 + 50 * sin(t * 2.1) + 20 * sin(t * 7.3);
        ph += f0 / kMic;
        double src = 0;
        if (ph >= 1) { ph -= 1; src = 1; }
        s = s * 1664525u + 1013904223u;
        const double noise = ((s >> 8) / 16777216.0 - 0.5);
        const double syl = 0.5 + 0.5 * sin(t * 2 * M_PI * 4);
        const double word = fmod(t, 3.0) < 2.4 ? 1 : 0;
        const double fric = fmod(t, 0.7) < 0.08 ? 1 : 0;
        const double x = src * (1 - fric) + noise * fric * 0.6;
        const double F[3] = {500 + 300 * sin(t * 3), 1500 + 500 * sin(t * 2.3), 2500}, B[3] = {80, 120, 160};
        double out = 0;
        for (int k = 0; k < 3; k++) {
            const double r = exp(-M_PI * B[k] / kMic), a1 = 2 * r * cos(2 * M_PI * F[k] / kMic), a2 = -r * r;
            const double y = x * (1 - r) + a1 * y1[k] + a2 * y2[k];
            y2[k] = y1[k];
            y1[k] = y;
            out += y;
        }
        o[i] = (int16_t)std::max(-32768.0, std::min(32767.0, out * 9000 * syl * word));
    }
    return o;
}

std::vector<int16_t> upsample(const std::vector<int16_t>& in, size_t piece = 4096)
{
    Upsampler up;
    std::vector<int16_t> out;
    for (size_t i = 0; i < in.size(); i += piece) up.push(&in[i], std::min(piece, in.size() - i), out);
    up.finish(out);
    return out;
}

std::string encode(const std::vector<int16_t>& mic, int complexity = kComplexity, size_t piece = 16384)
{
    std::string file;
    Encoder e;
    bool ok = e.begin((uint32_t)mic.size(), 0x464f4c49, [&](const uint8_t* p, size_t n) {
        file.append((const char*)p, n);
        return true;
    }, complexity);
    for (size_t i = 0; ok && i < mic.size(); i += piece) ok = e.push(&mic[i], std::min(piece, mic.size() - i));
    ok = ok && e.finish();
    CHECK(ok);
    CHECK(e.bytes() == file.size());
    CHECK(e.samples() == resampledLength((uint32_t)mic.size()));
    return file;
}

// Whole decode; `status` < 0 if damaged.
std::vector<int16_t> decode(const std::string& file, int& status, size_t piece = 1000)
{
    MemorySource src(file);
    Decoder d;
    std::vector<int16_t> out;
    status = 0;
    if (!d.open(&src)) { status = -2; return out; }
    std::vector<int16_t> buf(piece);
    while (true) {
        const int n = d.read(buf.data(), (int)piece);
        if (n < 0) { status = -1; return out; }
        if (n == 0) break;
        out.insert(out.end(), buf.begin(), buf.begin() + n);
        if (out.size() > kMaxSamples) { status = -3; return out; }
    }
    if (out.size() != d.length()) status = -4;
    return out;
}

double snrDb(const int16_t* ref, const int16_t* got, size_t n)
{
    double sig = 0, err = 0;
    for (size_t i = 0; i < n; i++) {
        sig += (double)ref[i] * ref[i];
        err += ((double)ref[i] - got[i]) * ((double)ref[i] - got[i]);
    }
    return err == 0 ? 200 : 10 * log10(sig / err);
}

// Mean absolute difference (dB) of band energies over 20 ms frames with
// speech in them: a codec-fair "does it sound like the input" measure (Opus
// keeps the spectrum, not the waveform).
double spectralDistance(const std::vector<int16_t>& a, const std::vector<int16_t>& b)
{
    const double bands[] = {200, 400, 700, 1000, 1500, 2000, 2700, 3500, 4500};
    const size_t frame = 240;
    double sum = 0;
    int count = 0;
    for (size_t at = 0; at + frame <= std::min(a.size(), b.size()); at += frame) {
        double ea = 0;
        for (size_t i = 0; i < frame; i++) ea += (double)a[at + i] * a[at + i];
        if (ea / frame < 300.0 * 300.0) continue;   // silence or very quiet
        for (double f : bands) {
            double ra = 0, ia = 0, rb = 0, ib = 0;
            for (size_t i = 0; i < frame; i++) {
                const double w = 0.5 - 0.5 * cos(2 * M_PI * i / frame);
                const double c = cos(2 * M_PI * f * i / kRate), s = sin(2 * M_PI * f * i / kRate);
                ra += a[at + i] * w * c; ia += a[at + i] * w * s;
                rb += b[at + i] * w * c; ib += b[at + i] * w * s;
            }
            const double da = 10 * log10(ra * ra + ia * ia + 1e3), db = 10 * log10(rb * rb + ib * ib + 1e3);
            sum += fabs(da - db);
            count++;
        }
    }
    return count ? sum / count : 99;
}

// Rewrites every page's CRC (so damage gets past the CRC to the parser and Opus).
void fixCrcs(std::string& f)
{
    size_t at = 0;
    while (at + 27 <= f.size() && memcmp(&f[at], "OggS", 4) == 0) {
        const size_t nseg = (uint8_t)f[at + 26];
        if (at + 27 + nseg > f.size()) return;
        size_t body = 0;
        for (size_t i = 0; i < nseg; i++) body += (uint8_t)f[at + 27 + i];
        const size_t total = 27 + nseg + body;
        if (at + total > f.size()) return;
        memset(&f[at + 22], 0, 4);
        const uint32_t crc = oggCrc((const uint8_t*)&f[at], total);
        for (int k = 0; k < 4; k++) f[at + 22 + k] = (char)(crc >> (8 * k));
        at += total;
    }
}

unsigned g_rand = 12345;
unsigned rnd() { g_rand = g_rand * 1103515245u + 12345u; return g_rand >> 8; }
} // namespace

static int bench()
{
    const std::vector<int16_t> mic = speech((size_t)(60 * kMic));
    printf("one minute of speech-like audio (mic rate), this PC, one core:\n");
    auto t0 = std::chrono::steady_clock::now();
    const std::vector<int16_t> up = upsample(mic);
    auto t1 = std::chrono::steady_clock::now();
    printf("  resample 10.9->12 kHz: %.1f ms\n", std::chrono::duration<double, std::milli>(t1 - t0).count());
    for (int cx : {0, 1, 2, 3, 5, 10}) {
        t0 = std::chrono::steady_clock::now();
        const std::string f = encode(mic, cx);
        t1 = std::chrono::steady_clock::now();
        int st = 0;
        const std::vector<int16_t> d = decode(f, st, 4096);
        auto t2 = std::chrono::steady_clock::now();
        printf("  complexity %2d: encode (incl. resample) %6.1f ms, decode %5.1f ms, %6zu bytes/min, spectral distance %.2f dB\n",
               cx, std::chrono::duration<double, std::milli>(t1 - t0).count(),
               std::chrono::duration<double, std::milli>(t2 - t1).count(), f.size(), spectralDistance(up, d));
    }
    printf("  PCM today: %zu bytes/min\n", mic.size() * 2 + 44);
    return 0;
}

int main(int argc, char** argv)
{
    if (argc > 1 && strcmp(argv[1], "--bench") == 0) return bench();
    if (argc > 2 && strcmp(argv[1], "--write") == 0) {   // a sample file for opusinfo / ffprobe / a player
        const std::string f = encode(speech((size_t)(20 * kMic)));
        FILE* o = fopen(argv[2], "wb");
        if (!o) return 1;
        fwrite(f.data(), 1, f.size(), o);
        fclose(o);
        return 0;
    }

    // ---- resampler: exact lengths, any push sizes, a clean sine.
    CHECK(resampledLength(0) == 0 && resampledLength(1) == 2 && resampledLength(10) == 11 && resampledLength(11) == 13);
    for (uint32_t n : {0u, 1u, 5u, 23u, 24u, 25u, 1000u, 16384u, 33333u}) {
        std::vector<int16_t> in(n, 100);
        CHECK(upsample(in, 7).size() == resampledLength(n));
        CHECK(upsample(in, 4096).size() == resampledLength(n));
    }
    {
        std::vector<int16_t> sine((size_t)kMic * 2);
        for (size_t i = 0; i < sine.size(); i++) sine[i] = (int16_t)(12000 * sin(2 * M_PI * 1000 * i / kMic));
        const std::vector<int16_t> a = upsample(sine, 1000), b = upsample(sine, 333);
        CHECK(a == b);   // the push sizes don't matter
        // Output k is the input at time k * 10 / 11: the same 1 kHz sine, no delay.
        std::vector<int16_t> ideal(a.size());
        for (size_t k = 0; k < a.size(); k++) ideal[k] = (int16_t)lrint(12000 * sin(2 * M_PI * 1000 * (k * 10.0 / 11) / kMic));
        const double snr = snrDb(&ideal[100], &a[100], a.size() - 200);
        printf("memocodec: resampler 1 kHz sine SNR %.1f dB\n", snr);
        CHECK(snr > 50);
        // DC passes at unity gain.
        std::vector<int16_t> dc(3000, 10000);
        const std::vector<int16_t> u = upsample(dc);
        CHECK(abs(u[1000] - 10000) <= 1);
    }

    // ---- round trip of 20 s of speech-like audio.
    const std::vector<int16_t> mic = speech((size_t)(20 * kMic));
    const std::vector<int16_t> up = upsample(mic);
    const std::string file = encode(mic);
    CHECK(file.compare(0, 4, "OggS") == 0);
    int status = 0;
    const std::vector<int16_t> dec = decode(file, status);
    CHECK(status == 0);
    CHECK(dec.size() == resampledLength((uint32_t)mic.size()));
    CHECK(dec.size() == up.size());
    const double dist = spectralDistance(up, dec);
    double eUp = 0, eDec = 0;
    for (size_t i = 0; i < up.size() && i < dec.size(); i++) { eUp += (double)up[i] * up[i]; eDec += (double)dec[i] * dec[i]; }
    const double level = 10 * log10(eDec / eUp);
    const double perMinute = file.size() * 60.0 / 20.0;
    printf("memocodec: 20 s -> %zu bytes (%.0f KB/min vs %.0f KB/min PCM), spectral distance %.2f dB, level %+.2f dB\n",
           file.size(), perMinute / 1024, kMic * 2 * 60 / 1024, dist, level);
    CHECK(perMinute < 150 * 1024);     // at least ~9x smaller than PCM
    CHECK(dist < 4.0);                 // sounds like the input
    CHECK(fabs(level) < 1.5);          // as loud
    // Aligned (the pre-skip is honoured): cross-correlation peaks at lag 0.
    {
        int best = 99;
        double bestC = -1e300;
        for (int lag = -20; lag <= 20; lag++) {
            double c = 0;
            for (size_t i = 2000; i + 2000 < up.size(); i++) c += (double)up[i] * dec[i + lag];
            if (c > bestC) { bestC = c; best = lag; }
        }
        CHECK(abs(best) <= 2);
    }
    // Decoding in other piece sizes gives the same samples.
    {
        int st = 0;
        CHECK(decode(file, st, 1) == dec && st == 0);
        CHECK(decode(file, st, 7777) == dec && st == 0);
    }
    // Pushing in other piece sizes makes the same file.
    CHECK(encode(mic, kComplexity, 1001) == file);
    // Silence and a very short memo.
    {
        int st = 0;
        const std::vector<int16_t> quiet(5000, 0);
        const std::vector<int16_t> q = decode(encode(quiet), st);
        CHECK(st == 0 && q.size() == resampledLength(5000));
        int peak = 0;
        for (int16_t v : q) peak = std::max(peak, abs((int)v));
        CHECK(peak < 50);
        const std::vector<int16_t> one(1, 1000);
        CHECK(decode(encode(one), st).size() == 2 && st == 0);
    }

    // ---- seeking lands exactly on the sample, and the audio there matches
    // a straight decode once the 80 ms preroll has settled the decoder.
    {
        MemorySource src(file);
        Decoder d;
        CHECK(d.open(&src));
        CHECK(d.length() == dec.size());
        std::vector<int16_t> buf(2400);
        double worst = 200;
        const uint32_t targets[] = {0, 1, 239, 240, 5000, 12000, 12001, 60000, 30000, 100, (uint32_t)dec.size() - 2400,
                                    (uint32_t)dec.size() / 2, 7, 200000 % (uint32_t)dec.size()};
        for (uint32_t t : targets) {
            CHECK(d.seek(t));
            CHECK(d.position() == t);
            int got = 0;
            while (got < 2400) {
                const int n = d.read(buf.data() + got, 2400 - got);
                if (n <= 0) break;
                got += n;
            }
            CHECK(got == 2400);
            CHECK(d.position() == t + 2400);
            double sig = 0, err = 0;
            for (int i = 0; i < got; i++) {
                sig += (double)dec[t + i] * dec[t + i];
                err += ((double)dec[t + i] - buf[i]) * ((double)dec[t + i] - buf[i]);
            }
            const double snr = sig < 1e6 ? 200 : (err == 0 ? 200 : 10 * log10(sig / err));
            if (t == 0) CHECK(err == 0);   // from the start it's the same decode
            worst = std::min(worst, snr);
        }
        printf("memocodec: seek then decode vs straight decode: worst SNR %.1f dB\n", worst);
        CHECK(worst > 12);
        // To the very end: nothing more, cleanly.
        CHECK(d.seek(d.length()));
        CHECK(d.read(buf.data(), 100) == 0 && !d.failed());
        // And back to the start: identical to the first decode.
        CHECK(d.seek(0));
        std::vector<int16_t> again;
        int n;
        while ((n = d.read(buf.data(), 2400)) > 0) again.insert(again.end(), buf.begin(), buf.begin() + n);
        CHECK(n == 0 && again == dec);
    }

    // ---- MemoClip filled the way memos::Loader does it: the block the player
    // wants first, then the rest; readyFrom only covers what's ready.
    {
        MemoClip clip;
        CHECK(clip.allocate((uint32_t)dec.size(), kRateHz));
        CHECK(clip.rate() == kRateHz && clip.samples() == dec.size());
        const size_t blocks = clip.blocks();
        CHECK(blocks == (dec.size() + memofmt::kChunkSamples - 1) / memofmt::kChunkSamples && blocks >= 10);
        CHECK(clip.readyFrom(0, 4096) == 0 && !clip.allReady());
        MemorySource src(file);
        Decoder d;
        CHECK(d.open(&src));
        clip.want((uint32_t)(dec.size() * 6 / 10));   // the player jumped ahead
        std::vector<long> order;
        long i;
        int steps = 0;
        while ((i = clip.nextToFill()) >= 0 && steps++ < 100) {
            order.push_back(i);
            const uint32_t start = (uint32_t)i * memofmt::kChunkSamples;
            if (d.position() != start) CHECK(d.seek(start));
            const uint32_t n = clip.blockSamples((size_t)i);
            uint32_t got = 0;
            while (got < n) {
                const int k = d.read(clip.blockData((size_t)i) + got, (int)std::min<uint32_t>(n - got, 4096));
                if (k <= 0) break;
                got += (uint32_t)k;
            }
            CHECK(got == n);
            clip.markReady((size_t)i);
            if (order.size() == 2) {
                // Ready from the wanted block on, not before it.
                const uint32_t w = clip.wanted();
                CHECK(clip.readyFrom(w, 100000) == std::min<uint32_t>(2 * memofmt::kChunkSamples - w % memofmt::kChunkSamples,
                                                                       clip.samples() - w));
                CHECK(clip.readyFrom(0, 100) == 0);
                clip.want(1000);   // then back near the start
            }
        }
        const long first = (long)(dec.size() * 6 / 10 / memofmt::kChunkSamples);
        CHECK(order.size() == blocks && order[0] == first && order[1] == first + 1 && order[2] == 0 && order[3] == 1);
        CHECK(clip.allReady() && clip.nextToFill() == -1 && clip.readyFrom(5, 4096) == 4096);
        // Blocks decoded straight on from the start are bit-identical to a
        // whole decode; where it jumped, the 80 ms preroll keeps it close.
        std::vector<int16_t> all(dec.size());
        clip.copyOut(0, all.data(), (uint32_t)all.size());
        CHECK(std::equal(all.begin(), all.begin() + first * memofmt::kChunkSamples, dec.begin()));
        const double snr = snrDb(dec.data(), all.data(), all.size());
        printf("memocodec: decoded out of order vs straight through: SNR %.1f dB\n", snr);
        CHECK(snr > 25);
        // A plain (recorded) clip is ready everywhere.
        MemoClip rec;
        rec.reserve(5000);
        CHECK(rec.append(mic.data(), 5000));
        CHECK(rec.allReady() && rec.readyFrom(100, 4096) == 4096 && rec.nextToFill() == -1);
        CHECK(rec.rate() == memofmt::kRateHz);
        rec.swap(clip);
        CHECK(rec.rate() == kRateHz && clip.rate() == memofmt::kRateHz && rec.samples() == dec.size());
    }

    // ---- damaged files are refused, never played as a clean end.
    {
        int truncatedOk = 0;
        for (size_t cut = 0; cut < file.size(); cut += 1 + file.size() / 300) {
            int st = 0;
            decode(file.substr(0, cut), st);
            if (st == 0) truncatedOk++;
        }
        CHECK(truncatedOk == 0);
        int st = 0;
        decode(file.substr(0, file.size() - 1), st);
        CHECK(st < 0);
        decode(file + "x", st);           // data after the end
        CHECK(st < 0);
        decode(file + file, st);          // a second stream after the end
        CHECK(st < 0);
        decode("", st);
        CHECK(st == -2);
        decode("RIFF....WAVEfmt ", st);
        CHECK(st == -2);
        // Every single flipped byte is caught (by the CRC, or the header checks).
        int flipsOk = 0;
        for (size_t at = 0; at < file.size(); at += 1 + file.size() / 400) {
            std::string f = file;
            f[at] ^= 0x10;
            decode(f, st);
            if (st == 0) flipsOk++;
        }
        CHECK(flipsOk == 0);
        // A page dropped from the middle (sequence numbers) is refused.
        size_t p3 = 0;
        for (int k = 0, at = 0; k < 4; k++) {
            at = (int)file.find("OggS", at + 1);
            if (k == 2) p3 = at;
            if (k == 3) { decode(file.substr(0, p3) + file.substr(at), st); CHECK(st < 0); }
        }
    }

    // ---- fuzz: random damage with the CRCs fixed up, so it reaches the page
    // parser, the header checks and Opus itself. Nothing may crash or hang;
    // whatever decodes stays within the promised length.
    {
        int refused = 0, runs = 0;
        const std::string small = encode(speech((size_t)(3 * kMic), 7));
        for (int i = 0; i < 3000; i++) {
            std::string f = small;
            const int kind = (int)(rnd() % 4);
            const int edits = 1 + (int)(rnd() % 8);
            for (int k = 0; k < edits && !f.empty(); k++) {
                const size_t at = rnd() % f.size();
                if (kind == 0) f[at] = (char)rnd();
                else if (kind == 1) f[at] ^= (char)(1 << (rnd() % 8));
                else if (kind == 2) f.erase(at, 1 + rnd() % 40);
                else f.insert(at, std::string(1 + rnd() % 8, (char)rnd()));
            }
            if (rnd() % 2) fixCrcs(f);
            int st = 0;
            const std::vector<int16_t> out = decode(f, st, 1 + rnd() % 5000);
            CHECK(out.size() <= kMaxSamples);
            if (st != 0) refused++;
            runs++;
            // Seeking around a damaged file is safe too.
            MemorySource src(f);
            Decoder d;
            if (d.open(&src)) {
                int16_t buf[512];
                for (int k = 0; k < 4; k++) {
                    if (!d.seek((uint32_t)(rnd() % (d.length() + 1)))) break;
                    if (d.read(buf, 512) < 0) break;
                }
            }
        }
        printf("memocodec: fuzz: %d damaged files, %d refused\n", runs, refused);
        CHECK(refused > runs / 2);
    }

    printf(fails ? "memocodec: %d FAILED\n" : "memocodec: all passed\n", fails);
    return fails != 0;
}
