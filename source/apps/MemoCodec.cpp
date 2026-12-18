#include "apps/MemoCodec.hpp"

#include <opus/opus.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace memocodec {

namespace {
void put16(uint8_t* p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
void put32(uint8_t* p, uint32_t v) { put16(p, v); put16(p + 2, v >> 16); }
uint32_t get16(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
uint32_t get32(const uint8_t* p) { return get16(p) | get16(p + 2) << 16; }
uint64_t get64(const uint8_t* p) { return (uint64_t)get32(p) | (uint64_t)get32(p + 4) << 32; }

// Modified Bessel function of the first kind, order 0 (for the Kaiser window).
double besselI0(double x)
{
    double sum = 1, term = 1;
    for (int k = 1; k < 30; k++) {
        term *= (x / (2 * k)) * (x / (2 * k));
        sum += term;
    }
    return sum;
}

constexpr uint32_t kHeadSize = 27;
constexpr size_t kMaxBody = 255 * 255;
} // namespace

uint32_t oggCrc(const uint8_t* p, size_t n, uint32_t crc)
{
    static uint32_t table[256];
    static bool made = false;
    if (!made) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t r = i << 24;
            for (int k = 0; k < 8; k++) r = (r & 0x80000000u) ? (r << 1) ^ 0x04c11db7u : r << 1;
            table[i] = r;
        }
        made = true;
    }
    for (size_t i = 0; i < n; i++) crc = (crc << 8) ^ table[((crc >> 24) ^ p[i]) & 0xff];
    return crc;
}

uint32_t resampledLength(uint32_t micSamples) { return (uint32_t)(((uint64_t)micSamples * 11 + 9) / 10); }

// ================================================================ Upsampler
Upsampler::Upsampler() : coef_(kUp * kTaps)
{
    // Input-rate units: output k sits at input time k * kDown / kUp. Each
    // phase uses inputs c-11 .. c+12 around c = floor(time).
    const double fc = 2.0 * 5200.0 / 10909.5;   // cutoff, relative to the input's Nyquist
    const double beta = 7.0, half = kTaps / 2.0;
    for (int p = 0; p < kUp; p++) {
        double sum = 0;
        for (int j = 0; j < kTaps; j++) {
            const double x = (kTaps / 2 - 1) - j + (double)p / kUp;   // time from the input to the output
            const double s = x == 0 ? 1.0 : sin(M_PI * fc * x) / (M_PI * fc * x);
            const double r = x / half;
            const double w = r <= -1 || r >= 1 ? 0.0 : besselI0(beta * sqrt(1 - r * r)) / besselI0(beta);
            coef_[p * kTaps + j] = (float)(s * w);
            sum += s * w;
        }
        for (int j = 0; j < kTaps; j++) coef_[p * kTaps + j] = (float)(coef_[p * kTaps + j] / sum);   // unity gain
    }
    // History before the first sample is silence.
    buf_.assign(kTaps / 2 - 1, 0.0f);
    base_ = 0;
}

void Upsampler::emit(std::vector<int16_t>& out, bool final)
{
    const uint64_t limit = resampledLength((uint32_t)std::min<uint64_t>(in_, 0xFFFFFFFFu));
    while (true) {
        const uint64_t m = out_ * kDown;
        const uint64_t c = m / kUp;
        const int p = (int)(m % kUp);
        if (final ? out_ >= limit : c + kTaps / 2 >= in_) break;
        // buf_[0] is input base_ - (kTaps/2 - 1), so input c - (kTaps/2 - 1) is at c - base_.
        const size_t at = (size_t)(c - base_);   // index of input c - kBack
        if (at + kTaps > buf_.size()) buf_.resize(at + kTaps, 0.0f);   // only when final: silence after the end
        const float* x = &buf_[at];
        const float* h = &coef_[p * kTaps];
        float acc = 0;
        for (int j = 0; j < kTaps; j++) acc += x[j] * h[j];
        const float v = std::max(-32768.0f, std::min(32767.0f, acc));
        out.push_back((int16_t)lrintf(v));
        out_++;
    }
    // Drop inputs no output needs any more.
    const uint64_t c = out_ * kDown / kUp;
    if (c > base_ + 4096) {
        const size_t drop = (size_t)(c - base_);
        buf_.erase(buf_.begin(), buf_.begin() + drop);
        base_ += drop;
    }
}

void Upsampler::push(const int16_t* in, size_t n, std::vector<int16_t>& out)
{
    for (size_t i = 0; i < n; i++) buf_.push_back((float)in[i]);
    in_ += n;
    emit(out, false);
}

void Upsampler::finish(std::vector<int16_t>& out) { emit(out, true); }

// ================================================================== Encoder
Encoder::~Encoder()
{
    if (enc_) opus_encoder_destroy(enc_);
}

bool Encoder::writePage(const std::vector<uint8_t>& body, const std::vector<uint8_t>& lacing, uint64_t granule,
                        uint8_t flags)
{
    std::vector<uint8_t> p(kHeadSize + lacing.size() + body.size());
    memcpy(&p[0], "OggS", 4);
    p[4] = 0;
    p[5] = flags;
    put32(&p[6], (uint32_t)granule);
    put32(&p[10], (uint32_t)(granule >> 32));
    put32(&p[14], serial_);
    put32(&p[18], seq_++);
    put32(&p[22], 0);
    p[26] = (uint8_t)lacing.size();
    if (!lacing.empty()) memcpy(&p[kHeadSize], lacing.data(), lacing.size());
    if (!body.empty()) memcpy(&p[kHeadSize + lacing.size()], body.data(), body.size());
    put32(&p[22], oggCrc(p.data(), p.size()));
    bytes_ += p.size();
    if (!sink_(p.data(), p.size())) return ok_ = false;
    return true;
}

bool Encoder::begin(uint32_t micSamples, uint32_t serial, Sink sink, int complexity)
{
    sink_ = std::move(sink);
    serial_ = serial;
    total_ = resampledLength(micSamples);
    int err = 0;
    enc_ = opus_encoder_create(kRate, 1, OPUS_APPLICATION_VOIP, &err);
    if (!enc_ || err != OPUS_OK) return ok_ = false;
    opus_encoder_ctl(enc_, OPUS_SET_BITRATE(kBitrate));
    opus_encoder_ctl(enc_, OPUS_SET_COMPLEXITY(complexity));
    opus_encoder_ctl(enc_, OPUS_SET_SIGNAL(OPUS_SIGNAL_VOICE));
    opus_encoder_ctl(enc_, OPUS_SET_VBR(1));
    opus_int32 la = 0;
    opus_encoder_ctl(enc_, OPUS_GET_LOOKAHEAD(&la));
    preskip_ = (uint32_t)la;
    ok_ = true;

    // OpusHead (RFC 7845 5.1), alone on the first page.
    std::vector<uint8_t> head(19);
    memcpy(&head[0], "OpusHead", 8);
    head[8] = 1;                       // version
    head[9] = 1;                       // channels
    put16(&head[10], preskip_ * 4);    // at 48 kHz
    put32(&head[12], kRate);           // the rate that was encoded
    put16(&head[16], 0);               // output gain
    head[18] = 0;                      // mapping family: mono
    if (!writePage(head, {19}, 0, 0x02)) return false;

    // OpusTags: the encoder, and the length for Folio.
    const char* vendor = opus_get_version_string();
    const std::string comments[2] = {std::string(kTag) + std::to_string(total_), "ENCODER=Folio"};
    std::vector<uint8_t> tags(8 + 4 + strlen(vendor) + 4);
    memcpy(&tags[0], "OpusTags", 8);
    put32(&tags[8], (uint32_t)strlen(vendor));
    memcpy(&tags[12], vendor, strlen(vendor));
    put32(&tags[12 + strlen(vendor)], 2);
    for (const std::string& c : comments) {
        const size_t at = tags.size();
        tags.resize(at + 4 + c.size());
        put32(&tags[at], (uint32_t)c.size());
        memcpy(&tags[at + 4], c.data(), c.size());
    }
    std::vector<uint8_t> lacing(tags.size() / 255, 255);
    lacing.push_back((uint8_t)(tags.size() % 255));
    return writePage(tags, lacing, 0, 0);
}

bool Encoder::page(bool last)
{
    if (packets_ == 0 && !last) return true;
    const uint64_t end = packetsTotal_ * kFrame;   // 12 kHz stream time after this page's packets
    const uint64_t granule = (last ? (uint64_t)preskip_ + total_ : end) * 4;
    const bool ok = writePage(body_, lacing_, granule, last ? 0x04 : 0);
    body_.clear();
    lacing_.clear();
    packets_ = 0;
    return ok;
}

bool Encoder::encodeFrames()
{
    size_t at = 0;
    uint8_t packet[1275];
    while (ok_ && pcm_.size() - at >= (size_t)kFrame) {
        const opus_int32 n = opus_encode(enc_, &pcm_[at], kFrame, packet, sizeof packet);
        if (n <= 0) { ok_ = false; break; }
        at += kFrame;
        encoded_ += kFrame;
        // A full page is written only once another packet follows, so the
        // last page always has packets (and the end-trimmed granule).
        if (packets_ >= kPacketsPerPage || lacing_.size() + n / 255 + 1 > 255) {
            if (!page(false)) break;
        }
        for (opus_int32 k = n; k >= 0; k -= 255) lacing_.push_back((uint8_t)std::min<opus_int32>(k, 255));
        body_.insert(body_.end(), packet, packet + n);
        packets_++;
        packetsTotal_++;
    }
    pcm_.erase(pcm_.begin(), pcm_.begin() + at);
    return ok_;
}

bool Encoder::push(const int16_t* mic, size_t n)
{
    if (!ok_) return false;
    up_.push(mic, n, pcm_);
    return encodeFrames();
}

bool Encoder::finish()
{
    if (!ok_) return false;
    up_.finish(pcm_);
    // Exactly as many samples as begin() was promised.
    if (encoded_ + pcm_.size() != total_) return ok_ = false;
    // Pad with silence so the packets cover the encoder's delay too.
    const uint64_t need = (uint64_t)preskip_ + total_;
    uint64_t have = encoded_ + pcm_.size();
    if (have < need) pcm_.resize(pcm_.size() + (size_t)(need - have), 0);
    have = encoded_ + pcm_.size();
    if (have % kFrame) pcm_.resize(pcm_.size() + (size_t)(kFrame - have % kFrame), 0);
    if (!encodeFrames()) return false;
    if (packetsTotal_ * kFrame < need || packetsTotal_ * kFrame >= need + kFrame) return ok_ = false;
    return page(true);
}

// ================================================================== Decoder
long MemorySource::read(uint8_t* buf, size_t max)
{
    const size_t n = std::min(max, data_.size() - pos_);
    if (n) memcpy(buf, data_.data() + pos_, n);
    pos_ += n;
    return (long)n;
}

Decoder::~Decoder()
{
    if (dec_) opus_decoder_destroy(dec_);
}

bool Decoder::fill(size_t need)
{
    while (in_.size() - inPos_ < need && !srcEnd_) {
        if (inPos_ > 0 && inPos_ >= in_.size() / 2) {
            in_.erase(in_.begin(), in_.begin() + inPos_);
            inPos_ = 0;
        }
        const size_t at = in_.size();
        in_.resize(at + 4096);
        const long n = src_->read(&in_[at], 4096);
        in_.resize(at + (n > 0 ? (size_t)n : 0));
        if (n <= 0) {
            srcEnd_ = true;
            if (n < 0) failed_ = true;
        }
    }
    return in_.size() - inPos_ >= need;
}

int Decoder::nextPage(Page& p)
{
    if (!fill(kHeadSize)) return in_.size() == inPos_ && !failed_ ? 0 : -1;
    const uint8_t* h = &in_[inPos_];
    if (memcmp(h, "OggS", 4) != 0 || h[4] != 0 || (h[5] & ~7) != 0) return -1;
    const uint32_t serial = get32(h + 14), seq = get32(h + 18);
    if (seq_ == 0 && serial_ == 0 && seq == 0) serial_ = serial;   // the first page names the stream
    if (serial != serial_ || seq != seq_) return -1;
    const size_t nseg = h[26];
    if (!fill(kHeadSize + nseg)) return -1;
    h = &in_[inPos_];
    size_t body = 0;
    for (size_t i = 0; i < nseg; i++) body += h[kHeadSize + i];
    if (body > kMaxBody || !fill(kHeadSize + nseg + body)) return -1;
    h = &in_[inPos_];
    const size_t total = kHeadSize + nseg + body;
    uint8_t zero[4] = {0, 0, 0, 0};
    uint32_t crc = oggCrc(h, 22);
    crc = oggCrc(zero, 4, crc);
    crc = oggCrc(h + 26, total - 26, crc);
    if (crc != get32(h + 22)) return -1;
    if (h[5] & 1) return -1;           // a continued packet: Folio never splits packets
    p.flags = h[5];
    p.granule = get64(h + 6);
    p.sizes.clear();
    size_t size = 0;
    for (size_t i = 0; i < nseg; i++) {
        size += h[kHeadSize + i];
        if (h[kHeadSize + i] < 255) {
            p.sizes.push_back((uint16_t)size);
            size = 0;
        }
    }
    if (size != 0 || (nseg > 0 && h[kHeadSize + nseg - 1] == 255)) return -1;   // a packet runs on to the next page
    p.body.assign(h + kHeadSize + nseg, h + total);
    inPos_ += total;
    seq_++;
    return 1;
}

bool Decoder::readHeaders()
{
    in_.clear();
    inPos_ = 0;
    srcEnd_ = false;
    serial_ = 0;
    seq_ = 0;
    Page p;
    if (nextPage(p) != 1 || p.flags != 0x02 || p.granule != 0 || p.sizes.size() != 1 || p.sizes[0] < 19) return false;
    const uint8_t* b = p.body.data();
    if (memcmp(b, "OpusHead", 8) != 0 || (b[8] & 0xF0) != 0 || b[9] != 1 || b[18] != 0) return false;
    const uint32_t preskip48 = get16(b + 10);
    if (preskip48 % 4) return false;
    preskip_ = preskip48 / 4;

    if (nextPage(p) != 1 || p.flags != 0 || p.granule != 0 || p.sizes.size() != 1 || p.sizes[0] < 16) return false;
    b = p.body.data();
    const size_t n = p.sizes[0];
    if (memcmp(b, "OpusTags", 8) != 0) return false;
    size_t at = 8;
    const uint32_t vendor = get32(b + at);
    if (vendor > n - 12) return false;
    at += 4 + vendor;
    if (at + 4 > n) return false;
    const uint32_t count = get32(b + at);
    at += 4;
    uint32_t length = 0;
    for (uint32_t i = 0; i < count; i++) {
        if (at + 4 > n) return false;
        const uint32_t len = get32(b + at);
        at += 4;
        if (len > n - at) return false;
        const size_t tag = sizeof kTag - 1;
        if (len > tag && len < tag + 11 && memcmp(b + at, kTag, tag) == 0) {
            uint64_t v = 0;
            for (size_t k = tag; k < len; k++) {
                if (b[at + k] < '0' || b[at + k] > '9') return false;
                v = v * 10 + (b[at + k] - '0');
            }
            if (v > kMaxSamples) return false;
            length = (uint32_t)v;
        }
        at += len;
    }
    if (length == 0) return false;
    length_ = length;
    page_ = Page();
    packet_ = packetOff_ = 0;
    pageStart_ = decodedTo_ = 0;
    sawEos_ = false;
    frame_.clear();
    frameOff_ = 0;
    return true;
}

bool Decoder::open(Source* src)
{
    src_ = src;
    failed_ = false;
    if (!readHeaders()) return fail();
    int err = 0;
    if (!dec_) dec_ = opus_decoder_create(kRate, 1, &err);
    if (!dec_ || err != OPUS_OK) return fail();
    opus_decoder_ctl(dec_, OPUS_RESET_STATE);
    pos_ = 0;
    discardTo_ = preskip_;
    return true;
}

bool Decoder::loadPage()
{
    const uint64_t start = pageStart_ + page_.sizes.size() * (uint64_t)kFrame;
    Page p;
    const int r = nextPage(p);
    if (r != 1 || sawEos_) return fail();   // ended without the last page, damaged, or data after the end
    if (p.flags & 0x02 || p.sizes.empty() || p.granule % 4) return fail();
    size_t off = 0;
    for (uint16_t s : p.sizes) {
        if (s == 0 || opus_packet_get_nb_samples(&p.body[off], s, kRate) != kFrame) return fail();
        off += s;
    }
    const uint64_t end = start + p.sizes.size() * (uint64_t)kFrame;
    const uint64_t g = p.granule / 4;
    if (p.flags & 0x04) {
        if (g != (uint64_t)preskip_ + length_ || g > end || g + kFrame <= end) return fail();
        sawEos_ = true;
    } else if (g != end) {
        return fail();
    }
    page_ = std::move(p);
    pageStart_ = start;
    packet_ = packetOff_ = 0;
    return true;
}

int Decoder::read(int16_t* out, int max)
{
    if (failed_ || !dec_) return -1;
    const uint64_t endTime = (uint64_t)preskip_ + length_;
    int given = 0;
    while (given < max) {
        if (frameOff_ < frame_.size()) {
            const int n = std::min<int>(max - given, (int)(frame_.size() - frameOff_));
            memcpy(out + given, &frame_[frameOff_], n * sizeof(int16_t));
            frameOff_ += n;
            given += n;
            continue;
        }
        if (decodedTo_ >= endTime) {
            // The end: it must be the last page, with nothing after it.
            if (!sawEos_ || fill(1)) { failed_ = true; return -1; }
            break;
        }
        if (packet_ >= page_.sizes.size()) {
            if (!loadPage()) return -1;
            continue;
        }
        const uint16_t size = page_.sizes[packet_];
        frame_.resize(kFrame);
        const int n = opus_decode(dec_, &page_.body[packetOff_], size, frame_.data(), kFrame, 0);
        packetOff_ += size;
        packet_++;
        if (n != kFrame) { failed_ = true; return -1; }
        // Keep only [discardTo_, endTime) of this frame.
        const uint64_t a = decodedTo_, b = decodedTo_ + kFrame;
        decodedTo_ = b;
        const uint64_t from = std::max(a, discardTo_), to = std::min(b, endTime);
        if (from >= to) { frame_.clear(); frameOff_ = 0; continue; }
        frameOff_ = (size_t)(from - a);
        frame_.resize((size_t)(to - a));
    }
    pos_ += (uint32_t)given;
    return given;
}

bool Decoder::seek(uint32_t sample)
{
    if (failed_ || !dec_) return false;
    if (sample > length_) sample = length_;
    const uint64_t target = (uint64_t)sample + preskip_;
    const uint64_t start = target > (uint64_t)kPreroll ? target - kPreroll : 0;
    const uint64_t pageEnd = pageStart_ + page_.sizes.size() * (uint64_t)kFrame;
    frame_.clear();
    frameOff_ = 0;
    if (page_.sizes.empty() || start < pageStart_) {
        // Back to the beginning (or nothing read yet).
        if (!src_->rewind() || !readHeaders()) return fail();
        if (!loadPage()) return false;
    } else if (start >= pageEnd) {
        if (!loadPage()) return false;
    }
    // Skip whole pages that end before decoding needs to start.
    while (pageStart_ + page_.sizes.size() * (uint64_t)kFrame <= start && !sawEos_)
        if (!loadPage()) return false;
    opus_decoder_ctl(dec_, OPUS_RESET_STATE);
    packet_ = packetOff_ = 0;
    decodedTo_ = pageStart_;
    discardTo_ = target;
    pos_ = sample;
    return true;
}

} // namespace memocodec
