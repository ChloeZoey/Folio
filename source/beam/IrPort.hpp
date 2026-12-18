#pragma once
// The 3DS infrared port through ir:u (3DS only).
//
// What 3dbrew says (IR Services, IRU:*): the IR chip is an I2C-to-UART bridge
// driving an IrDA transceiver and "only supports IrDA-SIR". ir:u moves raw
// UART bytes: no framing, no checksums, so Beam adds the SIR framing itself
// (Frame.hpp). Bit rates are codes (IRU:SetBitRate): 3 = 115200, 4 = 96000,
// 5 = 72000, 6 = 48000 (the default), 11 = 9600 ... 18 = 4800. A send is at
// most 0x800 bytes. A receive started with the "variable length" flag fills
// the shared memory as a ring buffer until cancelled; its count
// (GetRecvTransferCount, not wrapped by libctru, so called directly) is the
// total so far. The module seems to do one transfer at a time, so a send
// first cancels the receive and restarts it afterwards: the link is
// half-duplex anyway, and this also keeps us from hearing our own echo.
//
// ir:rst (the New 3DS C-stick, opened by hidInit) is a separate session;
// since system 8.0.0 two IR sessions may be open. If ir:u still won't open on
// a New 3DS, ir:rst is closed while beaming and reopened after.
//
// Use from one thread only (Beam's worker).

#include <3ds.h>
#include <cstddef>
#include <cstdint>

namespace beam {

class IrPort {
public:
    enum Rate : u8 { Bps115200 = 3, Bps96000 = 4, Bps9600 = 11 };

    ~IrPort() { close(); }
    bool open(Rate rate);
    void close();
    bool isOpen() const { return open_; }

    // New bytes received since the last call (up to `max`).
    size_t read(uint8_t* buf, size_t max);
    // Sends (blocking until the bytes are out), then listens again.
    bool write(const uint8_t* p, size_t n);

    const char* error() const { return error_; }
    u32 lost() const { return lost_; }   // bytes overwritten before we read them
    u32 heard() const { return heard_; } // bytes received in all

private:
    bool startRecv();
    void stopRecv();

    bool sendChunk(const uint8_t* p, u32 n);

    static constexpr u32 kShared = 0x1000;   // also the receive ring size
    Handle sendDone_ = 0;   // ir:u's send-finished event
    u32 baud_ = 9600;
    u32* shared_ = nullptr;
    bool open_ = false, receiving_ = false, closedIrrst_ = false;
    u32 consumed_ = 0;
    u32 lost_ = 0, heard_ = 0;
    // Bytes that came in before a receive was stopped (to send), not yet read.
    uint8_t pending_[kShared];
    u32 pendingLen_ = 0, pendingAt_ = 0;
    const char* error_ = "";
};

} // namespace beam
