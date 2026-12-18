#pragma once
// The Folio-to-Folio Beam protocol, as a pure state machine (no I/O, no
// clock of its own: the caller feeds it packets and the time, and sends what
// it queues). The same machine runs over local wireless (UDS: a packet is a
// datagram) and infrared (a packet is one SIR frame, see Frame.hpp).
// Host-tested in tests/beam_test.cpp, with a lossy loopback.
//
// The sending side drives everything; the receiving side only answers, so
// only one side has timers to get right:
//
//   sender                              receiver
//   Hello(min,max ver, nonceS, name) -> HelloAck(ver, nonceR, tagR, name)
//   Auth(tagS)                       -> AuthOk          (pairing code only)
//   Offer(kind, size, crc, chunk)    -> OfferOk | OfferNo(reason)
//     (kind 1-5 one item, 6 a bundle of several: Item.hpp's toBundle; a
//     Folio from before bundles answers OfferNo(Unknown) to kind 6)
//   Data(i, bytes) ...               -> DataAck(i)
//   Ask                              -> Pending (the user is deciding) | Verdict(accepted)
//   ...more offers...
//   Bye                              -> ByeAck
//   Cancel (either side, any time)
//
// Every request is resent after `rtoMs` until answered (Hello for as long as
// the sender waits; others up to `maxRetries` times). The receiver answers
// repeats idempotently (a repeated Data is acknowledged again). Frames carry
// the direction (so an infrared echo of our own frame is ignored) and the
// low byte of the sender's nonce (so leftovers from an earlier session are).
//
// With a pairing code (local wireless), tagR = HMAC(key, "FolioBeam-R" |
// nonceS | nonceR) proves to the sender that the receiver typed the code and
// tagS = HMAC(key, "FolioBeam-S" | nonceR | nonceS) proves it back; key is
// derived from the code (deriveCodeKeys), as is the UDS network passphrase.

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "beam/Frame.hpp"

namespace beam {

struct CodeKeys {
    std::vector<uint8_t> authKey;   // 32 bytes for the handshake
    std::string passphrase;         // 32 hex characters for the UDS network
};
// PBKDF2-SHA256(code, "Folio Beam v1", 1000 iterations, 64 bytes).
CodeKeys deriveCodeKeys(const std::string& code);
// Exactly `digits` ASCII digits.
bool isBeamCode(const std::string& s, size_t digits = 6);

enum class OfferNo : uint8_t { TooLarge = 1, Limit = 2, Unknown = 3, Busy = 4 };

class FolioLink {
public:
    enum class Role { Sender, Receiver };
    enum class Phase {
        Waiting,       // sender: calling for a receiver; receiver: listening
        Handshake,     // hello answered, checking the code
        Linked,        // between items
        Sending,       // sender: an item's chunks; receiver: collecting them
        Deciding,      // the receiver's user is looking at the item
        Done,          // finished normally
        Failed,        // see error()
        Cancelled,     // by us or the other side
    };

    struct Config {
        Role role = Role::Sender;
        bool useCode = false;
        std::vector<uint8_t> authKey;      // from deriveCodeKeys, when useCode
        std::vector<uint8_t> nonce;        // 16 random bytes (the caller's RNG)
        std::string name;                  // shown to the other side ("Ada")
        size_t chunk = 1024;               // payload bytes per Data frame
        uint32_t rtoMs = 300;              // resend after this long without an answer
        int maxRetries = 25;
        uint32_t idleMs = 15000;           // receiver: a linked sender went quiet
        uint32_t verdictMs = 180000;       // sender: how long the receiver's user may take
        int maxItems = 20;                 // receiver: items per session
        size_t maxItemBytes = 64 * 1024;   // receiver
        size_t maxBundleBytes = 512 * 1024;   // receiver: a bundle (kind 6, several items together)
    };

    explicit FolioLink(const Config& c);

    void start(uint64_t now);
    void onPacket(const uint8_t* p, size_t n, uint64_t now);
    void tick(uint64_t now);
    bool takePacket(Bytes& out);   // next packet to send, oldest first

    // Sender: items to send (JSON payloads with their kind), queued before
    // or during the session; finish() says no more will come (Bye after the
    // queue empties).
    void queue(uint8_t kind, const std::string& payload);
    void finish() { finishing_ = true; }

    // Receiver: a complete item (verified), handed over once.
    bool takeItem(uint8_t& kind, std::string& payload);
    void decide(bool accept);   // the user's answer for the item being decided

    void cancel(uint64_t now);  // tells the other side (a few times) and stops

    Phase phase() const { return phase_; }
    bool finished() const { return phase_ == Phase::Done || phase_ == Phase::Failed || phase_ == Phase::Cancelled; }
    const std::string& error() const { return error_; }
    const std::string& peerName() const { return peerName_; }
    // Progress of the item in flight.
    size_t bytesDone() const { return bytesDone_; }
    size_t bytesTotal() const { return bytesTotal_; }
    // Sender: answers so far.
    int accepted() const { return accepted_; }
    int declined() const { return declined_; }
    int refused() const { return refused_; }   // OfferNo
    int sent() const { return sentCount_; }
    // Receiver: items received in this session.
    int received() const { return receivedCount_; }
    int resends() const { return resends_; }

private:
    void sendFrame(FrameType t, uint16_t seq, const Bytes& payload);
    void request(FrameType t, const Bytes& payload, uint64_t now);   // a new request (seq++)
    void resend(uint64_t now);
    void next(uint64_t now);   // sender: what to ask next
    void fail(const char* why);
    void onSender(const Frame& f, uint64_t now);
    void onReceiver(const Frame& f, uint64_t now);
    void reply(const Frame& to, FrameType t, const Bytes& payload = Bytes());

    Config cfg_;
    Phase phase_ = Phase::Waiting;
    std::string error_, peerName_;
    std::deque<Bytes> out_;
    uint8_t session_ = 0;    // the sender's nonce[0]
    uint8_t dir_ = 0;        // our direction flag

    // Sender
    struct Pending { uint8_t kind; std::string data; };
    std::deque<Pending> queue_;
    bool finishing_ = false;
    uint16_t seq_ = 0;
    FrameType reqType_ = FrameType::Hello;
    Bytes reqPayload_;
    uint64_t sentAt_ = 0, startedAt_ = 0, askingSince_ = 0;
    int retries_ = 0;
    std::vector<uint8_t> peerNonce_;
    Pending cur_;
    size_t chunkIndex_ = 0, chunkCount_ = 0;
    int accepted_ = 0, declined_ = 0, refused_ = 0, sentCount_ = 0, resends_ = 0;
    bool waiting_ = false;      // a request is out, unanswered
    uint64_t nextAskAt_ = 0;    // after Pending: when to ask again
    int cancelSends_ = 0;
    uint64_t cancelAt_ = 0;

    // Receiver
    bool linked_ = false, authed_ = false;
    uint64_t lastHeard_ = 0;
    uint8_t inKind_ = 0;
    uint32_t inSize_ = 0, inCrc_ = 0;
    uint16_t inChunk_ = 0;
    std::string inData_;
    size_t nextChunk_ = 0;
    bool itemReady_ = false, handed_ = false, decided_ = false, verdict_ = false;
    bool haveLast_ = false;     // the last request's answer, for repeats
    uint16_t lastSeq_ = 0;
    Bytes lastReply_;
    int receivedCount_ = 0;
    size_t bytesDone_ = 0, bytesTotal_ = 0;
};

} // namespace beam
