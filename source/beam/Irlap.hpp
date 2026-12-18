#pragma once
// IrLAP 1.1, the minimum a Palm needs (pure; host-tested in tests/palm_test.cpp).
//
// Frames here are what goes inside the SIR wrapper (Frame.hpp adds the BOF,
// escapes, FCS and EOF): an address byte (7-bit connection address << 1 |
// C/R: 1 from the primary), a control byte and an information field.
//
//  - Discovery: the primary sends XID commands in 6 slots (A=FF C=3F, info
//    FI=01, source and destination device addresses little-endian, slot
//    flags, slot number, version 0) and a final one (slot FF) carrying its
//    hints and nickname; a secondary answers one slot with an XID response
//    (A=FE C=BF) carrying its own discovery info.
//  - Connection: SNRM (A=FF C=93: addresses, the connection address, our
//    parameters) answered by UA (C=73). We offer only 9600 baud, so the link
//    never changes speed, a window of 1 and frames of up to 2048 bytes (the
//    Palm is held to the 9600-baud line capacity anyway).
//  - Data: I-frames and RR polls in Normal Response Mode with a window of
//    one: every frame the primary sends has P set and gets exactly one reply
//    with F set. Unanswered polls are repeated after the F-timer.
//  - DISC / UA (or DM) to close; RD lets the secondary ask for it.
// Window 1 and one speed keep the state machine small; at 9600 baud that's
// about 900 bytes a second, plenty for a contact or a memo.

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "beam/Frame.hpp"

namespace beam {
namespace irlap {

// Control bytes (with the P/F bit 0x10 where it's always set).
constexpr uint8_t kPF = 0x10;
constexpr uint8_t kSnrm = 0x83, kDisc = 0x43, kUi = 0x03, kXidCmd = 0x2F, kTest = 0xE3;
constexpr uint8_t kUa = 0x63, kFrmr = 0x87, kDm = 0x0F, kRd = 0x43, kXidRsp = 0xAF;
constexpr uint8_t kRr = 0x01, kRnr = 0x05, kRej = 0x09, kSrej = 0x0D;
constexpr uint8_t kBroadcastCmd = 0xFF, kBroadcastRsp = 0xFE;
constexpr uint32_t kBroadcastAddr = 0xFFFFFFFF;

// Negotiation parameters (PI), see IrLAP 6.6.
enum Pi : uint8_t { BaudRate = 0x01, MaxTurnaround = 0x82, DataSize = 0x83, WindowSize = 0x84,
                    AdditionalBofs = 0x85, MinTurnaround = 0x86, LinkDisconnect = 0x08 };

struct Params {
    uint16_t baud = 0x02;        // bit 1: 9600
    uint8_t maxTurn = 0x01;      // 500 ms
    uint8_t dataSize = 0x3F;     // 64..2048 bytes
    uint8_t window = 0x01;       // 1 frame
    uint8_t bofs = 0x80;         // no extra BOFs
    uint8_t minTurn = 0x01;      // 10 ms
    uint8_t disconnect = 0x07;   // 3, 8 or 12 s
};
Bytes encodeParams(const Params& p);
bool parseParams(const uint8_t* p, size_t n, Params& out);   // unknown PIs skipped
// Largest data size in a mask (64 << highest bit), the extra BOFs a mask
// asks for (at 9600 baud and below the 115200 count is scaled down), the
// minimum turnaround in microseconds, the highest common baud bit.
int dataSizeBytes(uint8_t mask);
int extraBofs(uint8_t mask);
int minTurnaroundUs(uint8_t mask);
int baudOf(uint16_t mask);   // highest set: 2400, 9600 ... 4000000; 0 if none

struct Discovery {
    uint32_t saddr = 0, daddr = 0;
    uint8_t slotsCode = 1;       // 0:1, 1:6, 2:8, 3:16 slots
    uint8_t slot = 0;
    uint8_t hints[2] = {0, 0};
    std::string nickname;        // up to 22 bytes, ASCII (charset 0)
};
Bytes xidFrame(bool command, const Discovery& d, bool withInfo);
bool parseXid(const Bytes& f, Discovery& out, bool& command);

class Station {
public:
    enum class Role { Primary, Secondary };
    enum class State { Idle, Discovering, Connecting, Connected, Disconnecting, Closed, Failed };

    struct Config {
        Role role = Role::Primary;
        uint32_t address = 0x2A3D5F01;   // our 32-bit device address (random per session)
        uint8_t connAddr = 0x54;         // primary: our connection address (even, not 0xFE)
        std::string nickname = "Folio 3DS";
        uint8_t hints[2] = {0x82, 0x20}; // PDA/Palmtop + extension; OBEX
        Params params;
        uint32_t slotMs = 130;           // primary: per discovery slot, from queuing our XID: ~20-45 ms to send it at 9600, ~10 ms turnaround, ~45 ms for a reply with a name
        int discoveryRounds = 25;        // ~23 s of looking before giving up (7 slots of 130 ms a round)
        uint32_t fTimerMs = 500;
        int maxRetries = 12;
        uint32_t idlePollMs = 60;        // primary: polls while nothing is happening
        uint32_t secondaryIdleMs = 12000;
    };

    explicit Station(const Config& c);

    void start(uint64_t now);                 // primary: discover and connect; secondary: listen
    void onFrame(const Bytes& f, uint64_t now);
    void tick(uint64_t now);
    bool takeFrame(Bytes& out);

    void send(const Bytes& sdu) { tx_.push_back(sdu); }   // an LMP PDU to deliver
    bool receive(Bytes& sdu);                 // the next delivered LMP PDU
    bool txIdle() const { return tx_.empty(); }
    void disconnect(uint64_t now);            // primary: DISC; secondary: RD when polled

    State state() const { return state_; }
    const std::string& error() const { return error_; }
    const std::string& peerName() const { return peer_.nickname; }
    // What the peer asked for: our SIR frames need this many extra BOFs and
    // this pause after its last frame before we send.
    int peerExtraBofs() const { return extraBofs(peerParams_.bofs); }
    int peerMinTurnaroundUs() const { return minTurnaroundUs(peerParams_.minTurn); }
    size_t maxInfo() const { return mtu_; }   // largest I-frame payload we may send
    int baud() const { return baud_; }
    int retransmissions() const { return retrans_; }

private:
    void emit(uint8_t a, uint8_t c, const Bytes& info = Bytes());
    void sendXidSlot(uint64_t now);
    void negotiate(const Params& theirs);
    void primaryTurn(uint64_t now);
    void respond();                           // secondary: our one reply to a poll
    void ackUpTo(uint8_t nr);
    void fail(const char* why);
    void onPrimary(const Bytes& f, uint64_t now);
    void onSecondary(const Bytes& f, uint64_t now);

    Config cfg_;
    State state_ = State::Idle;
    std::string error_;
    std::deque<Bytes> out_, tx_, rx_;
    Discovery peer_;
    bool havePeer_ = false;
    Params peerParams_;
    size_t mtu_ = 64;
    int baud_ = 9600;
    uint8_t ca_ = 0;           // connection address (even)
    uint8_t vs_ = 0, vr_ = 0;  // send and receive state variables (mod 8)
    bool waitingF_ = false;
    uint64_t sentAt_ = 0, nextPollAt_ = 0, lastHeard_ = 0;
    int retries_ = 0, retrans_ = 0;
    Bytes lastCmd_;            // primary: the frame to repeat on timeout
    int slot_ = 0, round_ = 0;
    bool wantDisc_ = false;
    // Secondary discovery: the slot answered in this round.
    bool answered_ = false;
    uint32_t answeredTo_ = 0;
};

} // namespace irlap
} // namespace beam
