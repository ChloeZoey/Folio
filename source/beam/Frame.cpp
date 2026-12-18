#include "beam/Frame.hpp"

#include "beam/Crc.hpp"

namespace beam {

void putU16(Bytes& b, uint16_t v) { b.push_back((uint8_t)v); b.push_back((uint8_t)(v >> 8)); }
void putU32(Bytes& b, uint32_t v) { for (int i = 0; i < 4; i++) b.push_back((uint8_t)(v >> (8 * i))); }
uint16_t getU16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
uint32_t getU32(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

Bytes encodeFrame(const Frame& f)
{
    Bytes b;
    b.reserve(kFrameHeader + f.payload.size() + kFrameTrailer);
    b.push_back('F');
    b.push_back('B');
    b.push_back(f.version);
    b.push_back((uint8_t)f.type);
    b.push_back(f.flags);
    b.push_back(f.session);
    putU16(b, f.seq);
    putU16(b, (uint16_t)f.payload.size());
    b.insert(b.end(), f.payload.begin(), f.payload.end());
    putU32(b, crc32(b.data(), b.size()));
    return b;
}

Decode decodeFrame(const uint8_t* p, size_t n, Frame& out)
{
    if (n < kFrameHeader + kFrameTrailer) return Decode::TooShort;
    if (p[0] != 'F' || p[1] != 'B') return Decode::BadMagic;
    const size_t len = getU16(p + 8);
    if (len > kMaxPayload || kFrameHeader + len + kFrameTrailer != n) return Decode::BadLength;
    if (crc32(p, n - 4) != getU32(p + n - 4)) return Decode::BadCrc;
    out.version = p[2];
    out.type = (FrameType)p[3];
    out.flags = p[4];
    out.session = p[5];
    out.seq = getU16(p + 6);
    out.payload.assign(p + kFrameHeader, p + kFrameHeader + len);
    return Decode::Ok;
}

Bytes sirWrap(const uint8_t* data, size_t n, int extraBofs)
{
    Bytes out;
    out.reserve(n + n / 8 + 8 + (size_t)extraBofs);
    for (int i = 0; i < extraBofs; i++) out.push_back(kXbof);
    out.push_back(kBof);
    auto put = [&](uint8_t c) {
        if (c == kBof || c == kEof || c == kCe) {
            out.push_back(kCe);
            out.push_back(c ^ 0x20);
        } else {
            out.push_back(c);
        }
    };
    for (size_t i = 0; i < n; i++) put(data[i]);
    const uint16_t fcs = fcs16(data, n);
    put((uint8_t)fcs);
    put((uint8_t)(fcs >> 8));
    out.push_back(kEof);
    return out;
}

void SirDeframer::feed(const uint8_t* p, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        const uint8_t c = p[i];
        if (c == kBof) {   // a new frame (any half-received one is lost)
            in_ = true;
            esc_ = overflow_ = false;
            cur_.clear();
            continue;
        }
        if (!in_) continue;
        if (c == kEof) {
            in_ = false;
            if (esc_) { aborted_++; continue; }   // CE EOF: abort sequence
            if (overflow_) continue;
            if (cur_.size() < 3) continue;        // at least one byte and the FCS
            if (!fcsOk(cur_.data(), cur_.size())) { badFcs_++; continue; }
            cur_.resize(cur_.size() - 2);
            ready_.push_back(std::move(cur_));
            cur_.clear();
            continue;
        }
        if (c == kCe) { esc_ = true; continue; }
        const uint8_t v = esc_ ? (uint8_t)(c ^ 0x20) : c;
        esc_ = false;
        if (cur_.size() >= max_) overflow_ = true;
        else cur_.push_back(v);
    }
}

bool SirDeframer::take(Bytes& frame)
{
    if (ready_.empty()) return false;
    frame = std::move(ready_.front());
    ready_.erase(ready_.begin());
    return true;
}

} // namespace beam
