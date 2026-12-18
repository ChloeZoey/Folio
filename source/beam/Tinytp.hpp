#pragma once
// TinyTP 1.1 credit flow control (pure), without segmentation: OBEX runs
// over it as a byte stream, so a packet may span several TinyTP PDUs.
//   connect (in the IrLMP connect user data): P (0x80, parameters follow) |
//            initial credit; with P, a length byte and PI/PL/PV parameters
//   data:    M (0x80, more of this SDU) | credit granted; then the data
// A side may send one data PDU per credit it holds; a PDU with no data
// only grants credit.

#include <cstdint>
#include <deque>

#include "beam/Frame.hpp"

namespace beam {

class Tinytp {
public:
    static constexpr uint8_t kInitialCredit = 7;

    Bytes connectData() const { return Bytes{kInitialCredit}; }   // no parameters: no SAR
    // The peer's connect user data: its initial credit for us.
    void onConnect(const Bytes& user);

    // Outgoing stream: bytes to send, cut into PDUs of at most `maxData`.
    void write(const uint8_t* p, size_t n) { pending_.insert(pending_.end(), p, p + n); }
    void write(const Bytes& b) { write(b.data(), b.size()); }
    // The next PDU to send, if there's data and credit (or credit to give).
    bool nextPdu(Bytes& pdu, size_t maxData);

    // An incoming PDU; its data is appended to `stream`.
    void onPdu(const Bytes& pdu, Bytes& stream);

    bool idle() const { return pending_.empty(); }
    int sendCredit() const { return sendCredit_; }

private:
    std::deque<uint8_t> pending_;
    int sendCredit_ = 0;            // PDUs we may still send
    int remoteCredit_ = kInitialCredit;   // PDUs the peer may still send us
    int owed_ = 0;                  // credit to give back
};

} // namespace beam
