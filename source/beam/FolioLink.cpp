#include "beam/FolioLink.hpp"

#include <algorithm>

#include "beam/Crc.hpp"
#include "beam/Sha256.hpp"

namespace beam {

CodeKeys deriveCodeKeys(const std::string& code)
{
    const std::vector<uint8_t> k = pbkdf2Sha256(code, "Folio Beam v1", 1000, 64);
    CodeKeys out;
    out.authKey.assign(k.begin(), k.begin() + 32);
    out.passphrase = toHex(k.data() + 32, 16);
    return out;
}

bool isBeamCode(const std::string& s, size_t digits)
{
    if (s.size() != digits) return false;
    for (char c : s) if (c < '0' || c > '9') return false;
    return true;
}

namespace {
constexpr uint8_t kMinVersion = 1, kMaxVersion = 1;
constexpr size_t kNonce = 16, kTag = 32;
constexpr uint32_t kAskEveryMs = 1000;

void putName(Bytes& b, const std::string& name)
{
    const size_t n = std::min<size_t>(name.size(), 32);
    b.push_back((uint8_t)n);
    b.insert(b.end(), name.begin(), name.begin() + n);
}

bool getName(const Bytes& b, size_t at, std::string& out)
{
    if (at >= b.size()) return false;
    const size_t n = b[at];
    if (at + 1 + n > b.size() || n > 32) return false;
    out.assign(b.begin() + at + 1, b.begin() + at + 1 + n);
    return true;
}

Digest tag(const std::vector<uint8_t>& key, const char* label, const std::vector<uint8_t>& a, const std::vector<uint8_t>& b)
{
    std::vector<uint8_t> m(label, label + 11);
    m.insert(m.end(), a.begin(), a.end());
    m.insert(m.end(), b.begin(), b.end());
    return hmacSha256(key, m);
}
} // namespace

FolioLink::FolioLink(const Config& c) : cfg_(c)
{
    if (cfg_.nonce.size() < kNonce) cfg_.nonce.resize(kNonce, 0x5A);
    if (cfg_.chunk < 16) cfg_.chunk = 16;
    if (cfg_.chunk > kMaxPayload - 8) cfg_.chunk = kMaxPayload - 8;
    dir_ = cfg_.role == Role::Receiver ? 1 : 0;
    if (cfg_.role == Role::Sender) session_ = cfg_.nonce[0];
}

void FolioLink::start(uint64_t now)
{
    startedAt_ = now;
    lastHeard_ = now;
    if (cfg_.role != Role::Sender) return;
    Bytes b{kMinVersion, kMaxVersion, (uint8_t)(cfg_.useCode ? 1 : 0)};
    b.insert(b.end(), cfg_.nonce.begin(), cfg_.nonce.begin() + kNonce);
    putName(b, cfg_.name);
    request(FrameType::Hello, b, now);
}

void FolioLink::queue(uint8_t kind, const std::string& payload) { queue_.push_back({kind, payload}); }

void FolioLink::sendFrame(FrameType t, uint16_t seq, const Bytes& payload)
{
    Frame f;
    f.type = t;
    f.flags = dir_;
    f.session = session_;
    f.seq = seq;
    f.payload = payload;
    out_.push_back(encodeFrame(f));
}

void FolioLink::request(FrameType t, const Bytes& payload, uint64_t now)
{
    seq_++;
    reqType_ = t;
    reqPayload_ = payload;
    retries_ = 0;
    waiting_ = true;
    sentAt_ = now;
    sendFrame(t, seq_, payload);
}

void FolioLink::resend(uint64_t now)
{
    resends_++;
    sentAt_ = now;
    sendFrame(reqType_, seq_, reqPayload_);
}

bool FolioLink::takePacket(Bytes& out)
{
    if (out_.empty()) return false;
    out = std::move(out_.front());
    out_.pop_front();
    return true;
}

void FolioLink::fail(const char* why)
{
    if (finished()) return;
    phase_ = Phase::Failed;
    error_ = why;
    waiting_ = false;
}

void FolioLink::cancel(uint64_t now)
{
    if (finished()) return;
    phase_ = Phase::Cancelled;
    error_ = "Cancelled";
    waiting_ = false;
    cancelSends_ = 1;
    cancelAt_ = now;
    sendFrame(FrameType::Cancel, (uint16_t)(seq_ + 1), Bytes());
}

void FolioLink::next(uint64_t now)
{
    if (!queue_.empty()) {
        cur_ = std::move(queue_.front());
        queue_.pop_front();
        Bytes b{cur_.kind};
        putU32(b, (uint32_t)cur_.data.size());
        putU32(b, crc32((const uint8_t*)cur_.data.data(), cur_.data.size()));
        putU16(b, (uint16_t)cfg_.chunk);
        bytesDone_ = 0;
        bytesTotal_ = cur_.data.size();
        phase_ = Phase::Sending;
        request(FrameType::Offer, b, now);
    } else if (finishing_) {
        phase_ = Phase::Linked;
        request(FrameType::Bye, Bytes(), now);
    } else {
        phase_ = Phase::Linked;
        waiting_ = false;
    }
}

void FolioLink::tick(uint64_t now)
{
    if (phase_ == Phase::Cancelled && cancelSends_ > 0 && cancelSends_ < 3 && now - cancelAt_ >= cfg_.rtoMs) {
        cancelSends_++;
        cancelAt_ = now;
        sendFrame(FrameType::Cancel, (uint16_t)(seq_ + 1), Bytes());
    }
    if (finished()) return;
    if (cfg_.role == Role::Receiver) {
        if (linked_ && now - lastHeard_ > cfg_.idleMs) fail("Lost the connection");
        return;
    }
    if (phase_ == Phase::Linked && !waiting_ && (finishing_ || !queue_.empty())) next(now);
    if (phase_ == Phase::Deciding) {
        if (now - askingSince_ > cfg_.verdictMs) { fail("No answer from the other side"); return; }
        if (!waiting_ && now >= nextAskAt_) request(FrameType::Ask, Bytes(), now);
    }
    if (waiting_ && now - sentAt_ >= cfg_.rtoMs) {
        if (reqType_ != FrameType::Hello && ++retries_ > cfg_.maxRetries) {
            if (reqType_ == FrameType::Bye) {   // everything is delivered; the goodbye just got lost
                phase_ = Phase::Done;
                waiting_ = false;
            } else {
                fail("Lost the connection");
            }
            return;
        }
        resend(now);
    }
}

void FolioLink::onPacket(const uint8_t* p, size_t n, uint64_t now)
{
    Frame f;
    if (decodeFrame(p, n, f) != Decode::Ok) return;
    if ((f.flags & 1) == dir_) return;   // our own frame (an infrared echo)
    if (f.type == FrameType::Cancel) {
        if (finished() || (cfg_.role == Role::Receiver && (!linked_ || f.session != session_))) return;
        if (cfg_.role == Role::Sender && f.session != session_) return;
        phase_ = Phase::Cancelled;
        waiting_ = false;
        error_ = cfg_.role == Role::Sender ? "The other side cancelled" : "The sender cancelled";
        return;
    }
    if (finished()) return;
    if (cfg_.role == Role::Sender) onSender(f, now);
    else onReceiver(f, now);
}

// ------------------------------------------------------------------ sender
void FolioLink::onSender(const Frame& f, uint64_t now)
{
    if (f.session != session_ || !waiting_ || f.seq != seq_) return;
    const Bytes& b = f.payload;
    switch (f.type) {
    case FrameType::HelloAck: {
        if (reqType_ != FrameType::Hello) return;
        if (b.size() < 2 + kNonce) return;
        if (b[0] == 0) { fail("The other Folio needs updating"); return; }
        if ((b[1] != 0) != cfg_.useCode) { fail("The other side chose another way to beam"); return; }
        peerNonce_.assign(b.begin() + 2, b.begin() + 2 + kNonce);
        size_t at = 2 + kNonce;
        if (cfg_.useCode) {
            if (b.size() < at + kTag) return;
            const Digest want = tag(cfg_.authKey, "FolioBeam-R", cfg_.nonce, peerNonce_);
            if (!sameBytes(want.data(), b.data() + at, kTag)) { fail("The code didn't match"); return; }
            at += kTag;
        }
        getName(b, at, peerName_);
        if (cfg_.useCode) {
            phase_ = Phase::Handshake;
            const Digest t = tag(cfg_.authKey, "FolioBeam-S", peerNonce_, cfg_.nonce);
            request(FrameType::Auth, Bytes(t.begin(), t.end()), now);
        } else {
            next(now);
        }
        return;
    }
    case FrameType::AuthOk:
        if (reqType_ == FrameType::Auth) next(now);
        return;
    case FrameType::OfferOk:
        if (reqType_ != FrameType::Offer) return;
        chunkIndex_ = 0;
        chunkCount_ = std::max<size_t>(1, (cur_.data.size() + cfg_.chunk - 1) / cfg_.chunk);
        [[fallthrough]];
    case FrameType::DataAck: {
        if (f.type == FrameType::DataAck) {
            if (reqType_ != FrameType::Data || b.size() < 2 || getU16(b.data()) != chunkIndex_) return;
            chunkIndex_++;
            bytesDone_ = std::min(cur_.data.size(), chunkIndex_ * cfg_.chunk);
        }
        if (chunkIndex_ < chunkCount_) {
            Bytes d;
            putU16(d, (uint16_t)chunkIndex_);
            const size_t from = chunkIndex_ * cfg_.chunk;
            const size_t len = std::min(cfg_.chunk, cur_.data.size() - std::min(from, cur_.data.size()));
            d.insert(d.end(), cur_.data.begin() + from, cur_.data.begin() + from + len);
            request(FrameType::Data, d, now);
        } else {
            phase_ = Phase::Deciding;
            askingSince_ = now;
            request(FrameType::Ask, Bytes(), now);
        }
        return;
    }
    case FrameType::OfferNo:
        if (reqType_ != FrameType::Offer) return;
        refused_++;
        switch (b.empty() ? 0 : b[0]) {
        case (uint8_t)OfferNo::TooLarge: error_ = "Too large for the other side"; break;
        case (uint8_t)OfferNo::Limit: error_ = "The other side has taken all it will this time"; break;
        case (uint8_t)OfferNo::Unknown:
            error_ = cur_.kind == 6 ? "The other Folio needs updating to take several at once"
                                    : "The other Folio can't take this kind of item";
            break;
        default: error_ = "The other side is busy"; break;
        }
        next(now);
        return;
    case FrameType::Pending:
        if (reqType_ != FrameType::Ask) return;
        waiting_ = false;
        nextAskAt_ = now + kAskEveryMs;
        return;
    case FrameType::Verdict:
        if (reqType_ != FrameType::Ask) return;
        if (!b.empty() && b[0]) accepted_++;
        else declined_++;
        sentCount_++;
        next(now);
        return;
    case FrameType::ByeAck:
        if (reqType_ != FrameType::Bye) return;
        waiting_ = false;
        phase_ = Phase::Done;
        return;
    default: return;
    }
}

// ---------------------------------------------------------------- receiver
void FolioLink::reply(const Frame& to, FrameType t, const Bytes& payload)
{
    sendFrame(t, to.seq, payload);
    haveLast_ = true;
    lastSeq_ = to.seq;
    lastReply_ = out_.back();
}

void FolioLink::onReceiver(const Frame& f, uint64_t now)
{
    const Bytes& b = f.payload;
    if (f.type == FrameType::Hello) {
        if (linked_ && f.session != session_) return;   // someone else, while we're busy
        if (linked_ && haveLast_ && f.seq == lastSeq_) { out_.push_back(lastReply_); return; }
        if (linked_) return;
        if (b.size() < 3 + kNonce) return;
        std::string name;
        if (!getName(b, 3 + kNonce, name)) return;
        session_ = f.session;
        lastHeard_ = now;
        const uint8_t hi = std::min(b[1], kMaxVersion), lo = std::max(b[0], kMinVersion);
        Bytes r{(uint8_t)(hi >= lo ? hi : 0), (uint8_t)(cfg_.useCode ? 1 : 0)};
        r.insert(r.end(), cfg_.nonce.begin(), cfg_.nonce.begin() + kNonce);
        if (hi < lo || (b[2] != 0) != cfg_.useCode) {   // can't talk: say why, stay free for another sender
            reply(f, FrameType::HelloAck, r);
            haveLast_ = false;
            return;
        }
        peerNonce_.assign(b.begin() + 3, b.begin() + 3 + kNonce);
        peerName_ = name;
        if (cfg_.useCode) {
            const Digest t = tag(cfg_.authKey, "FolioBeam-R", peerNonce_, cfg_.nonce);
            r.insert(r.end(), t.begin(), t.end());
        }
        putName(r, cfg_.name);
        linked_ = true;
        authed_ = !cfg_.useCode;
        phase_ = cfg_.useCode ? Phase::Handshake : Phase::Linked;
        reply(f, FrameType::HelloAck, r);
        return;
    }
    if (!linked_ || f.session != session_) return;
    lastHeard_ = now;
    if (haveLast_ && f.seq == lastSeq_) {   // a repeat: the answer was lost
        // Except an Ask, whose answer may have changed (Pending -> Verdict).
        if (f.type != FrameType::Ask) { out_.push_back(lastReply_); return; }
    }
    if (!authed_) {
        if (f.type != FrameType::Auth || b.size() < kTag) return;
        const Digest want = tag(cfg_.authKey, "FolioBeam-S", cfg_.nonce, peerNonce_);
        if (!sameBytes(want.data(), b.data(), kTag)) {
            sendFrame(FrameType::Cancel, f.seq, Bytes());
            fail("The code didn't match");
            return;
        }
        authed_ = true;
        phase_ = Phase::Linked;
        reply(f, FrameType::AuthOk);
        return;
    }
    switch (f.type) {
    case FrameType::Offer: {
        if (b.size() < 11) return;
        const uint8_t kind = b[0];
        const uint32_t size = getU32(b.data() + 1);
        uint8_t no = 0;
        if (itemReady_ && !decided_) no = (uint8_t)OfferNo::Busy;
        else if (receivedCount_ >= cfg_.maxItems) no = (uint8_t)OfferNo::Limit;
        else if (kind < 1 || kind > 6) no = (uint8_t)OfferNo::Unknown;
        else if (size == 0 || size > (kind == 6 ? cfg_.maxBundleBytes : cfg_.maxItemBytes)) no = (uint8_t)OfferNo::TooLarge;
        if (no) { reply(f, FrameType::OfferNo, Bytes{no}); return; }
        inKind_ = kind;
        inSize_ = size;
        inCrc_ = getU32(b.data() + 5);
        inChunk_ = getU16(b.data() + 9);
        inData_.clear();
        inData_.reserve(size);
        nextChunk_ = 0;
        itemReady_ = handed_ = decided_ = false;
        bytesDone_ = 0;
        bytesTotal_ = size;
        phase_ = Phase::Sending;
        reply(f, FrameType::OfferOk);
        return;
    }
    case FrameType::Data: {
        if (phase_ != Phase::Sending || b.size() < 2) return;
        const uint16_t index = getU16(b.data());
        const size_t len = b.size() - 2;
        if (index == nextChunk_) {
            if (inData_.size() + len > inSize_ || len > inChunk_) {
                sendFrame(FrameType::Cancel, f.seq, Bytes());
                fail("The item arrived damaged");
                return;
            }
            inData_.append((const char*)b.data() + 2, len);
            nextChunk_++;
            bytesDone_ = inData_.size();
            if (inData_.size() == inSize_) {
                if (crc32((const uint8_t*)inData_.data(), inData_.size()) != inCrc_) {
                    sendFrame(FrameType::Cancel, f.seq, Bytes());
                    fail("The item arrived damaged");
                    return;
                }
                itemReady_ = true;
                receivedCount_++;
                phase_ = Phase::Deciding;
            }
        } else if (index > nextChunk_) {
            return;   // not ours to acknowledge yet
        }
        Bytes r;
        putU16(r, index);
        reply(f, FrameType::DataAck, r);
        return;
    }
    case FrameType::Ask:
        if (itemReady_ && !decided_) reply(f, FrameType::Pending);
        else {
            reply(f, FrameType::Verdict, Bytes{(uint8_t)(itemReady_ && verdict_ ? 1 : 0)});
            if (phase_ == Phase::Deciding) phase_ = Phase::Linked;
        }
        return;
    case FrameType::Bye:
        reply(f, FrameType::ByeAck);
        phase_ = Phase::Done;
        return;
    default: return;
    }
}

bool FolioLink::takeItem(uint8_t& kind, std::string& payload)
{
    if (!itemReady_ || handed_) return false;
    handed_ = true;
    kind = inKind_;
    payload = inData_;
    return true;
}

void FolioLink::decide(bool accept)
{
    if (!itemReady_ || decided_) return;
    decided_ = true;
    verdict_ = accept;
}

} // namespace beam
