#include "apps/TunerMath.hpp"

#include <algorithm>
#include <cmath>

namespace tuner {

namespace {
constexpr float kThreshold = 0.12f;   // YIN: first dip of the normalized difference below this
constexpr double kPi = 3.14159265358979323846;

int maxLag(float rate) { return (int)std::ceil(rate / kMinHz) + 2; }
int minLag(float rate) { return std::max(2, (int)std::floor(rate / kMaxHz)); }

// Vertex of the parabola through (-1, a), (0, b), (1, c): offset from 0.
float parabola(float a, float b, float c)
{
    const float den = a - 2 * b + c;
    if (den <= 0) return 0;
    return std::clamp(0.5f * (a - c) / den, -0.5f, 0.5f);
}
} // namespace

int samplesNeeded(float rate) { return kWindow + maxLag(rate) + 1; }

Pitch detect(const float* in, int n, float rate, std::vector<float>& work, float minLevel)
{
    Pitch p;
    const int lagMax = maxLag(rate), lagMin = minLag(rate);
    const int need = kWindow + lagMax + 1;
    if (n < need) return p;
    const float* x0 = in + (n - need);   // the newest samples

    // Without the mean (the mic's offset), and the level.
    work.resize(need + 2 * (lagMax + 1));
    float* x = work.data();
    float* d = x + need;                 // difference function, 0..lagMax
    float* dn = d + lagMax + 1;          // cumulative-mean-normalized
    double mean = 0;
    for (int i = 0; i < need; i++) mean += x0[i];
    mean /= need;
    double energy = 0;
    for (int i = 0; i < need; i++) {
        x[i] = (float)(x0[i] - mean);
        energy += (double)x[i] * x[i];
    }
    p.level = (float)std::sqrt(energy / need);
    if (p.level < minLevel) return p;

    // d(tau) = sum over the window of (x[j] - x[j + tau])^2. The cost of the
    // whole analysis: kWindow * lagMax multiply-adds.
    d[0] = 0;
    for (int tau = 1; tau <= lagMax; tau++) {
        const float* a = x;
        const float* b = x + tau;
        float s0 = 0, s1 = 0;
        int j = 0;
        for (; j + 1 < kWindow; j += 2) {
            const float e0 = a[j] - b[j], e1 = a[j + 1] - b[j + 1];
            s0 += e0 * e0;
            s1 += e1 * e1;
        }
        for (; j < kWindow; j++) { const float e = a[j] - b[j]; s0 += e * e; }
        d[tau] = s0 + s1;
    }
    dn[0] = 1;
    double running = 0;
    for (int tau = 1; tau <= lagMax; tau++) {
        running += d[tau];
        dn[tau] = running > 0 ? (float)(d[tau] * tau / running) : 1;
    }

    // The first dip below the threshold (its bottom); else the deepest.
    int best = -1;
    for (int tau = lagMin; tau < lagMax; tau++) {
        if (dn[tau] < kThreshold) {
            while (tau + 1 < lagMax && dn[tau + 1] < dn[tau]) tau++;
            best = tau;
            break;
        }
    }
    if (best < 0) {
        best = lagMin;
        for (int tau = lagMin; tau < lagMax; tau++)
            if (dn[tau] < dn[best]) best = tau;
        if (dn[best] > 0.35f) return p;   // nothing periodic: noise, speech
    }
    p.clarity = std::clamp(1 - dn[best], 0.0f, 1.0f);
    if (best <= 1 || best >= lagMax) return p;
    float period = best + parabola(d[best - 1], d[best], d[best + 1]);

    // Finer: the dip at the largest whole number of periods that fits is
    // just as deep, and the same interpolation error there is divided by
    // that number (a few cents at 1 period, a fraction of one at 5).
    const int k = (int)((lagMax - 2) / period);
    if (k >= 2) {
        const int centre = (int)std::lround(k * period);
        const int reach = std::max(2, (int)std::ceil(k * 0.03f * period));
        int lo = std::max(2, centre - reach), hi = std::min(lagMax - 1, centre + reach);
        int m = lo;
        for (int tau = lo; tau <= hi; tau++)
            if (d[tau] < d[m]) m = tau;
        if (m > lo && m < hi) {
            const float refined = (m + parabola(d[m - 1], d[m], d[m + 1])) / k;
            if (std::fabs(refined - period) < 0.03f * period) period = refined;
        }
    }
    p.hz = rate / period;
    return p;
}

// ----------------------------------------------------------------- notes

Note noteFor(float hz, float a4)
{
    static const char* const kNames[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    Note n;
    if (hz <= 0 || a4 <= 0) return n;
    const double m = 69 + 12 * std::log2(hz / a4);
    n.midi = (int)std::lround(m);
    n.cents = (float)((m - n.midi) * 100);
    n.name = kNames[((n.midi % 12) + 12) % 12];
    n.octave = (int)std::floor(n.midi / 12.0) - 1;
    return n;
}

float hzOf(int midi, float a4) { return (float)(a4 * std::pow(2.0, (midi - 69) / 12.0)); }

int nearestString(float hz, float a4)
{
    if (hz <= 0) return -1;
    const double m = 69 + 12 * std::log2(hz / a4);
    int best = 0;
    for (int i = 1; i < 6; i++)
        if (std::fabs(m - kStrings[i]) < std::fabs(m - kStrings[best])) best = i;
    return best;
}

float Smoother::add(float hz)
{
    if (hz <= 0) { n_ = 0; return 0; }
    // A jump of more than about half a semitone is a new note: start over.
    if (n_ > 0 && std::fabs(1200 * std::log2(hz / last_[(n_ - 1) % 5])) > 60) n_ = 0;
    last_[n_ % 5] = hz;
    n_++;
    const int count = std::min(n_, 5);
    float v[5];
    for (int i = 0; i < count; i++) {   // insertion sort (at most five)
        int j = i;
        for (; j > 0 && v[j - 1] > last_[i]; j--) v[j] = v[j - 1];
        v[j] = last_[i];
    }
    return count % 2 ? v[count / 2] : 0.5f * (v[count / 2 - 1] + v[count / 2]);
}

// -------------------------------------------------------------- metronome

const char* tempoName(int bpm)
{
    if (bpm < 60) return "Largo";
    if (bpm < 76) return "Adagio";
    if (bpm < 108) return "Andante";
    if (bpm < 120) return "Moderato";
    if (bpm < 168) return "Allegro";
    if (bpm < 200) return "Presto";
    return "Prestissimo";
}

int TapTempo::tap(double t)
{
    if (n_ > 0 && t - times_[(n_ - 1) % 6] > 2.0) n_ = 0;
    times_[n_ % 6] = t;
    n_++;
    const int count = std::min(n_, 6);
    if (count < 2) return 0;
    const double first = times_[(n_ - count) % 6], last = times_[(n_ - 1) % 6];
    const double interval = (last - first) / (count - 1);
    if (interval <= 0) return 0;
    return std::clamp((int)std::lround(60.0 / interval), kMinBpm, kMaxBpm);
}

std::vector<int16_t> makeClick(float rate, bool accent)
{
    // A short "tock": a sine that starts at once and dies away in ~25 ms,
    // with a little of the octave above for bite.
    const float hz = accent ? 1760 : 1175, amp = accent ? 0.9f : 0.6f;
    const int n = (int)(rate * 0.035f);
    std::vector<int16_t> out(n);
    for (int i = 0; i < n; i++) {
        const double t = i / (double)rate;
        const double env = std::exp(-t / 0.007) * std::min(1.0, t / 0.0006);
        const double v = std::sin(2 * kPi * hz * t) + 0.3 * std::sin(4 * kPi * hz * t);
        out[i] = (int16_t)std::lround(std::clamp(v * env * amp / 1.3, -1.0, 1.0) * 32767);
    }
    return out;
}

MetronomeSynth::MetronomeSynth(float rate) : rate_(rate), click_(makeClick(rate, false)), accent_(makeClick(rate, true)) {}

void MetronomeSynth::setTempo(int bpm)
{
    bpm_ = std::clamp(bpm, kMinBpm, kMaxBpm);
    // The next beat comes one beat (at the new tempo) after the last.
    if (next_ > last_) next_ = std::max((double)pos_, last_ + samplesPerBeat());
}

void MetronomeSynth::setBeats(int beats)
{
    beats_ = std::clamp(beats, 1, kMaxBeats);
    if (beat_ >= beats_) beat_ = 0;
}

void MetronomeSynth::start()
{
    next_ = (double)pos_;
    last_ = next_ - samplesPerBeat();
    beat_ = 0;
    playing_ = nullptr;
}

void MetronomeSynth::render(int16_t* out, int n, std::vector<Beat>* beats)
{
    for (int i = 0; i < n; i++, pos_++) {
        if ((double)pos_ >= next_) {
            const bool accent = beat_ == 0 && beats_ > 1;
            playing_ = accent ? &accent_ : &click_;
            clickAt_ = 0;
            if (beats) beats->push_back({pos_, beat_});
            last_ = next_;
            next_ += samplesPerBeat();
            beat_ = (beat_ + 1) % beats_;
        }
        int16_t v = 0;
        if (playing_) {
            v = (*playing_)[clickAt_++];
            if (clickAt_ >= playing_->size()) playing_ = nullptr;
        }
        out[i] = v;
    }
}

} // namespace tuner
