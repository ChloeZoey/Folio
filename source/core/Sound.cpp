#include "core/Sound.hpp"

#include <3ds.h>
#include <cmath>
#include <cstring>
#include <vector>

#include "core/Settings.hpp"
#include "core/Synth.hpp"

namespace {

constexpr int kRate = synth::kRate;
constexpr int kAlarmChannel = 8;
constexpr int kPreviewChannel = 9;
constexpr float kUiVolume = 0.8f;        // taps and chimes
// Ringtones are rendered right up to full scale (UI sounds peak at about a
// third of it), then played through a channel volume that swells from
// kRingStart to 1.0 over kSwellSec: loud, but not a jump-scare.
constexpr float kRingStart = 0.45f, kSwellSec = 6.0f;
constexpr float kPreviewVolume = 0.7f;
constexpr float kPi = 3.14159265f;

struct Note {
    float freq;     // Hz (0 = rest)
    float start;    // seconds
    float length;   // seconds
    float volume;   // 0..1
};

struct Buffer {
    s16* data = nullptr;
    u32 samples = 0;
    ndspWaveBuf wave{};
};

bool g_ok = false;
Buffer g_sfx[(int)Sfx::Count];

// Ringtones are rendered the first time they're needed. Two wave buffers
// share each one's samples: a looping one for ringing, a one-shot for previews.
struct Ringtone {
    s16* data = nullptr;
    ndspWaveBuf loop{};
    ndspWaveBuf once{};
};
std::vector<Ringtone> g_tones;
bool g_alarmOn = false;
u64 g_alarmStart = 0;   // osGetTime() when it started ringing

// Renders notes as soft sine tones with a quick attack and exponential decay,
// plus a quiet octave overtone for a glassy "system UI" timbre.
Buffer render(const std::vector<Note>& notes, float total)
{
    Buffer b;
    b.samples = (u32)(total * kRate);
    b.data = (s16*)linearAlloc(b.samples * sizeof(s16));
    if (!b.data) return b;
    std::vector<float> mix(b.samples, 0.0f);
    for (const Note& n : notes) {
        if (n.freq <= 0) continue;
        u32 s0 = (u32)(n.start * kRate);
        u32 len = (u32)(n.length * kRate);
        for (u32 i = 0; i < len && s0 + i < b.samples; i++) {
            float t = (float)i / kRate;
            float attack = fminf(1.0f, t / 0.004f);
            float decay = expf(-t * 6.0f / n.length);
            float v = sinf(2 * kPi * n.freq * t) + 0.25f * sinf(4 * kPi * n.freq * t);
            mix[s0 + i] += v * attack * decay * n.volume;
        }
    }
    for (u32 i = 0; i < b.samples; i++) {
        float v = fmaxf(-1.0f, fminf(1.0f, mix[i]));
        b.data[i] = (s16)(v * 26000.0f);
    }
    DSP_FlushDataCache(b.data, b.samples * sizeof(s16));
    b.wave.data_vaddr = b.data;
    b.wave.nsamples = b.samples;
    return b;
}

void setVolume(int ch, float volume)
{
    float mix[12] = {0};
    mix[0] = mix[1] = volume;
    ndspChnSetMix(ch, mix);
}

void setupChannel(int ch)
{
    ndspChnReset(ch);
    ndspChnSetInterp(ch, NDSP_INTERP_LINEAR);
    ndspChnSetRate(ch, (float)kRate);
    ndspChnSetFormat(ch, NDSP_FORMAT_MONO_PCM16);
    setVolume(ch, kUiVolume);
}

Ringtone* ringtone(int tone)
{
    if (!g_ok) return nullptr;
    Ringtone& r = g_tones[synth::clampTone(tone)];
    if (!r.data) {
        const std::vector<int16_t> pcm = synth::renderTone(tone);
        r.data = (s16*)linearAlloc(pcm.size() * sizeof(s16));
        if (!r.data) return nullptr;
        memcpy(r.data, pcm.data(), pcm.size() * sizeof(s16));
        DSP_FlushDataCache(r.data, pcm.size() * sizeof(s16));
        r.loop.data_vaddr = r.once.data_vaddr = r.data;
        r.loop.nsamples = r.once.nsamples = (u32)pcm.size();
        r.loop.looping = true;
    }
    return &r;
}

void queue(int ch, ndspWaveBuf& wave)
{
    ndspChnWaveBufClear(ch);
    wave.status = NDSP_WBUF_FREE;
    ndspChnWaveBufAdd(ch, &wave);
}

} // namespace

namespace sound {

void init()
{
    g_ok = R_SUCCEEDED(ndspInit());
    if (!g_ok) return;
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    for (int ch = 0; ch <= kPreviewChannel; ch++) setupChannel(ch);
    setVolume(kPreviewChannel, kPreviewVolume);
    g_tones.assign(synth::toneCount(), Ringtone{});

    g_sfx[(int)Sfx::Tap]     = render({{1760, 0, 0.035f, 0.35f}}, 0.04f);
    g_sfx[(int)Sfx::Open]    = render({{784, 0, 0.08f, 0.4f}, {1175, 0.05f, 0.12f, 0.4f}}, 0.18f);
    g_sfx[(int)Sfx::Close]   = render({{1175, 0, 0.08f, 0.35f}, {784, 0.05f, 0.12f, 0.35f}}, 0.18f);
    g_sfx[(int)Sfx::Toggle]  = render({{1320, 0, 0.05f, 0.35f}}, 0.06f);
    g_sfx[(int)Sfx::Success] = render({{1047, 0, 0.1f, 0.4f}, {1568, 0.07f, 0.22f, 0.4f}}, 0.3f);
    g_sfx[(int)Sfx::Error]   = render({{330, 0, 0.12f, 0.5f}, {262, 0.1f, 0.18f, 0.5f}}, 0.3f);
    g_sfx[(int)Sfx::Chime]   = render({{880, 0, 0.3f, 0.35f}, {1109, 0.12f, 0.3f, 0.35f},
                                       {1319, 0.24f, 0.45f, 0.35f}}, 0.7f);
}

void fini()
{
    if (!g_ok) return;
    ndspExit();
    for (Buffer& b : g_sfx) if (b.data) linearFree(b.data);
    for (Ringtone& r : g_tones) if (r.data) linearFree(r.data);
    g_tones.clear();
    g_ok = false;
}

void play(Sfx s)
{
    if (!g_ok || !settings().sounds) return;
    int ch = (int)s;   // one channel per effect, so effects don't cut each other off
    Buffer& b = g_sfx[ch];
    if (!b.data) return;
    ndspChnWaveBufClear(ch);
    b.wave.status = NDSP_WBUF_FREE;
    ndspChnWaveBufAdd(ch, &b.wave);
}

int toneCount() { return synth::toneCount(); }
const char* toneName(int tone) { return synth::toneName(tone); }

void startAlarm(int tone)
{
    if (!g_ok || g_alarmOn) return;
    Ringtone* r = ringtone(tone);
    if (!r) return;
    stopPreview();
    setVolume(kAlarmChannel, kRingStart);
    queue(kAlarmChannel, r->loop);
    g_alarmOn = true;
    g_alarmStart = osGetTime();
}

void updateAlarm()
{
    if (!g_ok || !g_alarmOn) return;
    // Even steps in loudness: the volume grows by the same factor each second.
    const float t = fminf(1.0f, (osGetTime() - g_alarmStart) / (kSwellSec * 1000.0f));
    setVolume(kAlarmChannel, kRingStart * powf(1.0f / kRingStart, t));
}

void stopAlarm()
{
    if (!g_ok) return;
    ndspChnWaveBufClear(kAlarmChannel);
    g_alarmOn = false;
}

bool alarmPlaying() { return g_alarmOn; }

void preview(int tone)
{
    if (!g_ok || g_alarmOn) return;
    if (Ringtone* r = ringtone(tone)) queue(kPreviewChannel, r->once);
}

void stopPreview()
{
    if (g_ok) ndspChnWaveBufClear(kPreviewChannel);
}

} // namespace sound
