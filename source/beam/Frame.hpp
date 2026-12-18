#pragma once
// Beam's two framings (pure; host-tested in tests/beam_test.cpp).
//
// 1. Folio frames, the unit of the Folio-to-Folio protocol (FolioLink) over
//    both local wireless (one frame per UDS packet) and infrared (one frame
//    per SIR frame, below):
//
//      0  'F' 'B'        magic
//      2  version        protocol version of this frame's format (1)
//      3  type           FrameType
//      4  flags          bit 0: sent by the receiving side (see FolioLink)
//      5  session        low byte of the sender's session nonce, so stale
//                        frames from an earlier session are ignored
//      6  seq   u16 LE   request number; a reply echoes its request's
//      8  len   u16 LE   payload length (<= kMaxPayload)
//     10  payload
//     ..  crc32 u32 LE   over everything before it
//
// 2. IrDA SIR asynchronous framing (IrLAP 1.1 section 10.1), which the 3DS's
//    ir:u does not do: it sends and receives raw UART bytes (the IR chip
//    only adds the SIR pulse shaping). A frame on the air is
//      XBOF... BOF(0xC0) <data + FCS16, escaped> EOF(0xC1)
//    where 0xC0, 0xC1 and 0x7D inside are sent as 0x7D, byte ^ 0x20. The
//    FCS is CRC-16/CCITT (see Crc.hpp), low byte first. Used for the Palm
//    (IrLAP frames) and, as a datagram layer, for Folio frames over IR.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace beam {

using Bytes = std::vector<uint8_t>;

// ------------------------------------------------------------ Folio frames
constexpr uint8_t kProtoVersion = 1;
constexpr size_t kFrameHeader = 10, kFrameTrailer = 4;
constexpr size_t kMaxPayload = 1400;   // fits a UDS data frame (0x5C6 bytes)

enum class FrameType : uint8_t {
    Hello = 1, HelloAck = 2,
    Auth = 3, AuthOk = 4,
    Offer = 5, OfferOk = 6, OfferNo = 7,
    Data = 8, DataAck = 9,
    Ask = 10, Pending = 11, Verdict = 12,
    Bye = 13, ByeAck = 14,
    Cancel = 15,
};

struct Frame {
    uint8_t version = kProtoVersion;
    FrameType type = FrameType::Hello;
    uint8_t flags = 0;
    uint8_t session = 0;
    uint16_t seq = 0;
    Bytes payload;
};

enum class Decode { Ok, TooShort, BadMagic, BadLength, BadCrc };

Bytes encodeFrame(const Frame& f);
Decode decodeFrame(const uint8_t* p, size_t n, Frame& out);

// Little helpers for payloads.
void putU16(Bytes& b, uint16_t v);
void putU32(Bytes& b, uint32_t v);
uint16_t getU16(const uint8_t* p);
uint32_t getU32(const uint8_t* p);

// --------------------------------------------------------------- IrDA SIR
constexpr uint8_t kXbof = 0xFF, kBof = 0xC0, kEof = 0xC1, kCe = 0x7D;

// The bytes to send for one frame: `extraBofs` XBOFs, BOF, the escaped data
// and its FCS, EOF.
Bytes sirWrap(const uint8_t* data, size_t n, int extraBofs = 0);
inline Bytes sirWrap(const Bytes& b, int extraBofs = 0) { return sirWrap(b.data(), b.size(), extraBofs); }

// Turns received bytes back into frames (FCS checked and removed). Bytes
// outside BOF..EOF are ignored, a BOF restarts the frame, an escape followed
// by EOF aborts it, and frames over `maxFrame` are dropped.
class SirDeframer {
public:
    explicit SirDeframer(size_t maxFrame = 2048 + 8) : max_(maxFrame) {}
    void feed(const uint8_t* p, size_t n);
    bool take(Bytes& frame);   // the next good frame, oldest first
    int badFcs() const { return badFcs_; }
    int aborted() const { return aborted_; }
    void reset() { in_ = esc_ = false; cur_.clear(); }

private:
    size_t max_;
    bool in_ = false, esc_ = false, overflow_ = false;
    Bytes cur_;
    std::vector<Bytes> ready_;
    int badFcs_ = 0, aborted_ = 0;
};

} // namespace beam
