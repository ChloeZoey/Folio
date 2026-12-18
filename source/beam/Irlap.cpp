#include "beam/Irlap.hpp"

#include <algorithm>

namespace beam {
namespace irlap {

// ------------------------------------------------------------- parameters
Bytes encodeParams(const Params& p)
{
    Bytes b;
    b.push_back(BaudRate);
    if (p.baud > 0xFF) { b.push_back(2); b.push_back((uint8_t)p.baud); b.push_back((uint8_t)(p.baud >> 8)); }
    else { b.push_back(1); b.push_back((uint8_t)p.baud); }
    const uint8_t rest[][2] = {{MaxTurnaround, p.maxTurn}, {DataSize, p.dataSize}, {WindowSize, p.window},
                               {AdditionalBofs, p.bofs}, {MinTurnaround, p.minTurn}, {LinkDisconnect, p.disconnect}};
    for (auto& r : rest) { b.push_back(r[0]); b.push_back(1); b.push_back(r[1]); }
    return b;
}

bool parseParams(const uint8_t* p, size_t n, Params& out)
{
    size_t i = 0;
    bool baud = false;
    while (i + 2 <= n) {
        const uint8_t pi = p[i], pl = p[i + 1];
        if (i + 2 + pl > n) return false;
        const uint8_t* v = p + i + 2;
        if (pl >= 1) {
            switch (pi) {
            case BaudRate: out.baud = (uint16_t)(v[0] | (pl >= 2 ? v[1] << 8 : 0)); baud = true; break;
            case MaxTurnaround: out.maxTurn = v[0]; break;
            case DataSize: out.dataSize = v[0]; break;
            case WindowSize: out.window = v[0]; break;
            case AdditionalBofs: out.bofs = v[0]; break;
            case MinTurnaround: out.minTurn = v[0]; break;
            case LinkDisconnect: out.disconnect = v[0]; break;
            default: break;
            }
        }
        i += 2 + pl;
    }
    return baud;
}

int dataSizeBytes(uint8_t mask)
{
    for (int b = 5; b >= 0; b--) if (mask & (1 << b)) return 64 << b;
    return 64;
}

int extraBofs(uint8_t mask)
{
    static const int at115k[8] = {48, 24, 12, 5, 3, 2, 1, 0};
    for (int b = 0; b < 8; b++)
        if (mask & (1 << b)) return (at115k[b] * 9600 + 115199) / 115200;   // we always run at 9600
    return 0;
}

int minTurnaroundUs(uint8_t mask)
{
    static const int us[8] = {10000, 5000, 1000, 500, 100, 50, 10, 0};
    for (int b = 0; b < 8; b++) if (mask & (1 << b)) return us[b];
    return 10000;
}

int baudOf(uint16_t mask)
{
    static const int rates[9] = {2400, 9600, 19200, 38400, 57600, 115200, 576000, 1152000, 4000000};
    for (int b = 8; b >= 0; b--) if (mask & (1 << b)) return rates[b];
    return 0;
}

// --------------------------------------------------------------- discovery
Bytes xidFrame(bool command, const Discovery& d, bool withInfo)
{
    Bytes f{command ? kBroadcastCmd : kBroadcastRsp, (uint8_t)((command ? kXidCmd : kXidRsp) | kPF), 0x01};
    for (int i = 0; i < 4; i++) f.push_back((uint8_t)(d.saddr >> (8 * i)));
    for (int i = 0; i < 4; i++) f.push_back((uint8_t)(d.daddr >> (8 * i)));
    f.push_back(d.slotsCode);
    f.push_back(d.slot);
    f.push_back(0x00);   // IrLAP version
    if (withInfo) {
        f.push_back(d.hints[0]);
        if (d.hints[0] & 0x80) f.push_back(d.hints[1]);
        f.push_back(0x00);   // charset: ASCII
        f.insert(f.end(), d.nickname.begin(), d.nickname.begin() + std::min<size_t>(d.nickname.size(), 22));
    }
    return f;
}

bool parseXid(const Bytes& f, Discovery& out, bool& command)
{
    if (f.size() < 14 || f[2] != 0x01) return false;
    const uint8_t c = f[1] & ~kPF;
    if (c != kXidCmd && c != kXidRsp) return false;
    command = c == kXidCmd;
    out = Discovery();
    out.saddr = (uint32_t)f[3] | (uint32_t)f[4] << 8 | (uint32_t)f[5] << 16 | (uint32_t)f[6] << 24;
    out.daddr = (uint32_t)f[7] | (uint32_t)f[8] << 8 | (uint32_t)f[9] << 16 | (uint32_t)f[10] << 24;
    out.slotsCode = f[11] & 0x03;
    out.slot = f[12];
    size_t i = 14;
    // Hints: bytes with the extension bit (0x80) continue; keep the first two.
    for (int h = 0; i < f.size(); h++) {
        const uint8_t b = f[i++];
        if (h < 2) out.hints[h] = b;
        if (!(b & 0x80)) break;
    }
    if (i < f.size()) {
        i++;   // charset
        for (; i < f.size() && out.nickname.size() < 22; i++) {
            const uint8_t ch = f[i];
            if (ch == 0) break;
            out.nickname += (ch >= 0x20 && ch < 0x7F) ? (char)ch : '?';
        }
    }
    return true;
}

// ----------------------------------------------------------------- station
namespace {
uint32_t le32(const Bytes& f, size_t at)
{
    return (uint32_t)f[at] | (uint32_t)f[at + 1] << 8 | (uint32_t)f[at + 2] << 16 | (uint32_t)f[at + 3] << 24;
}
void putLe32(Bytes& b, uint32_t v) { for (int i = 0; i < 4; i++) b.push_back((uint8_t)(v >> (8 * i))); }
bool isI(uint8_t c) { return (c & 1) == 0; }
bool isS(uint8_t c) { return (c & 3) == 1; }
} // namespace

Station::Station(const Config& c) : cfg_(c)
{
    ca_ = (uint8_t)(cfg_.connAddr & 0xFE);
    if (ca_ == 0 || ca_ == 0xFE) ca_ = 0x54;
}

void Station::emit(uint8_t a, uint8_t c, const Bytes& info)
{
    Bytes f{a, c};
    f.insert(f.end(), info.begin(), info.end());
    out_.push_back(std::move(f));
}

bool Station::takeFrame(Bytes& out)
{
    if (out_.empty()) return false;
    out = std::move(out_.front());
    out_.pop_front();
    return true;
}

bool Station::receive(Bytes& sdu)
{
    if (rx_.empty()) return false;
    sdu = std::move(rx_.front());
    rx_.pop_front();
    return true;
}

void Station::fail(const char* why)
{
    if (state_ == State::Failed || state_ == State::Closed) return;
    state_ = State::Failed;
    error_ = why;
}

void Station::start(uint64_t now)
{
    lastHeard_ = now;
    if (cfg_.role == Role::Secondary) { state_ = State::Idle; return; }
    state_ = State::Discovering;
    slot_ = 0;
    round_ = 0;
    sendXidSlot(now);
}

void Station::sendXidSlot(uint64_t now)
{
    Discovery d;
    d.saddr = cfg_.address;
    d.daddr = kBroadcastAddr;
    d.slotsCode = 1;   // 6 slots (Palm OS is known to dislike 8)
    const bool final = slot_ >= 6;
    d.slot = final ? 0xFF : (uint8_t)slot_;
    d.hints[0] = cfg_.hints[0];
    d.hints[1] = cfg_.hints[1];
    d.nickname = cfg_.nickname;
    out_.push_back(xidFrame(true, d, final));
    sentAt_ = now;
}

void Station::negotiate(const Params& theirs)
{
    peerParams_ = theirs;
    baud_ = baudOf((uint16_t)(theirs.baud & cfg_.params.baud));
    // What we may send per frame: the peer's data size, held to what a
    // 9600-baud line carries in one turn (400 bytes in 500 ms).
    const int lineCap = 9600 / 10 * (theirs.maxTurn & 1 ? 500 : theirs.maxTurn & 2 ? 250 : theirs.maxTurn & 4 ? 100 : 50) / 1000 - 32;
    int size = dataSizeBytes(theirs.dataSize);
    while (size > 64 && size > lineCap) size /= 2;
    mtu_ = (size_t)size;
}

void Station::disconnect(uint64_t now)
{
    (void)now;
    if (state_ == State::Connected) wantDisc_ = true;
    else if (state_ != State::Failed) state_ = State::Closed;
}

void Station::ackUpTo(uint8_t nr)
{
    // Window 1: the frame in flight (tx_.front(), sent as Ns = vs_) is
    // acknowledged once the peer expects vs_ + 1.
    if (!tx_.empty() && nr == ((vs_ + 1) & 7)) {
        tx_.pop_front();
        vs_ = (vs_ + 1) & 7;
    }
}

void Station::primaryTurn(uint64_t now)
{
    Bytes f;
    if (wantDisc_ && tx_.empty()) {
        f = {(uint8_t)(ca_ | 1), (uint8_t)(kDisc | kPF)};
        state_ = State::Disconnecting;
    } else if (!tx_.empty()) {
        f = {(uint8_t)(ca_ | 1), (uint8_t)(vr_ << 5 | kPF | vs_ << 1)};
        f.insert(f.end(), tx_.front().begin(), tx_.front().end());
    } else {
        f = {(uint8_t)(ca_ | 1), (uint8_t)(vr_ << 5 | kPF | kRr)};
    }
    lastCmd_ = f;
    out_.push_back(f);
    waitingF_ = true;
    sentAt_ = now;
    retries_ = 0;
}

void Station::respond()
{
    if (wantDisc_ && tx_.empty()) {
        emit(ca_, kRd | kPF);
    } else if (!tx_.empty()) {
        Bytes f{ca_, (uint8_t)(vr_ << 5 | kPF | vs_ << 1)};
        f.insert(f.end(), tx_.front().begin(), tx_.front().end());
        out_.push_back(std::move(f));
    } else {
        emit(ca_, (uint8_t)(vr_ << 5 | kPF | kRr));
    }
}

void Station::tick(uint64_t now)
{
    switch (state_) {
    case State::Discovering:
        if (now - sentAt_ < cfg_.slotMs) return;
        if (slot_ < 6) {
            slot_++;
            sendXidSlot(now);   // slot 6 is the final frame (slot FF, with our info)
            return;
        }
        if (havePeer_) {
            Bytes info;
            putLe32(info, cfg_.address);
            putLe32(info, peer_.saddr);
            info.push_back(ca_);
            const Bytes p = encodeParams(cfg_.params);
            info.insert(info.end(), p.begin(), p.end());
            emit(kBroadcastCmd, kSnrm | kPF, info);
            lastCmd_ = out_.back();
            state_ = State::Connecting;
            waitingF_ = true;
            sentAt_ = now;
            retries_ = 0;
            return;
        }
        if (++round_ >= cfg_.discoveryRounds) { fail("No Palm answered"); return; }
        slot_ = 0;
        sendXidSlot(now);
        return;
    case State::Connecting:
    case State::Disconnecting:
    case State::Connected:
        if (cfg_.role == Role::Secondary) {
            if (state_ == State::Connected && now - lastHeard_ > cfg_.secondaryIdleMs) fail("The Palm went quiet");
            return;
        }
        if (waitingF_) {
            if (now - sentAt_ < cfg_.fTimerMs) return;
            if (++retries_ > cfg_.maxRetries) {
                if (state_ == State::Disconnecting) { state_ = State::Closed; return; }
                fail(state_ == State::Connecting ? "The Palm didn't accept the connection" : "The Palm stopped answering");
                return;
            }
            retrans_++;
            out_.push_back(lastCmd_);
            sentAt_ = now;
            return;
        }
        if (state_ == State::Connected && now >= nextPollAt_) primaryTurn(now);
        return;
    default: return;
    }
}

void Station::onFrame(const Bytes& f, uint64_t now)
{
    if (f.size() < 2) return;
    if (cfg_.role == Role::Primary) onPrimary(f, now);
    else onSecondary(f, now);
}

void Station::onPrimary(const Bytes& f, uint64_t now)
{
    if (f[0] & 1) return;   // a command: our own echo, or another primary
    const uint8_t c = f[1];
    if (state_ == State::Discovering) {
        Discovery d;
        bool cmd;
        if (f[0] == kBroadcastRsp && parseXid(f, d, cmd) && !cmd && d.daddr == cfg_.address && !havePeer_) {
            peer_ = d;
            havePeer_ = true;
        }
        return;
    }
    if ((f[0] & 0xFE) != ca_) return;
    if (!(c & kPF)) return;   // only the final frame of a reply matters with a window of 1
    lastHeard_ = now;
    if (state_ == State::Connecting) {
        if ((c & ~kPF) == kUa && f.size() >= 10) {
            Params theirs;
            parseParams(f.data() + 10, f.size() - 10, theirs);
            if (!(theirs.baud & cfg_.params.baud)) { fail("The Palm can't talk at 9600 baud"); return; }
            negotiate(theirs);
            state_ = State::Connected;
            waitingF_ = false;
            vs_ = vr_ = 0;
            nextPollAt_ = now;
        } else if ((c & ~kPF) == kDm) {
            fail("The Palm refused the connection");
        }
        return;
    }
    if (state_ == State::Disconnecting) {
        if ((c & ~kPF) == kUa || (c & ~kPF) == kDm) { state_ = State::Closed; waitingF_ = false; }
        return;
    }
    if (state_ != State::Connected) return;
    bool data = false;
    if (isI(c)) {
        const uint8_t ns = (c >> 1) & 7, nr = c >> 5;
        ackUpTo(nr);
        if (ns == vr_) {
            rx_.push_back(Bytes(f.begin() + 2, f.end()));
            vr_ = (vr_ + 1) & 7;
            data = true;
        }
    } else if (isS(c)) {
        ackUpTo(c >> 5);
    } else {
        const uint8_t u = c & ~kPF;
        if (u == kRd) wantDisc_ = true;
        else if (u == kDm || u == kFrmr) { fail("The Palm closed the link"); return; }
    }
    waitingF_ = false;
    const bool busy = isS(c) && (c & 0x0F) == kRnr;   // RNR: ask again shortly
    nextPollAt_ = busy ? now + 100 : (data || !tx_.empty() || wantDisc_) ? now : now + cfg_.idlePollMs;
}

void Station::onSecondary(const Bytes& f, uint64_t now)
{
    if (!(f[0] & 1)) return;   // a response: our own echo
    const uint8_t c = f[1];
    if (f[0] == kBroadcastCmd && (c & ~kPF) == kXidCmd) {
        if (state_ == State::Connected) return;
        Discovery d;
        bool cmd;
        if (!parseXid(f, d, cmd) || !cmd) return;
        if (d.daddr != kBroadcastAddr && d.daddr != cfg_.address) return;
        if (d.slot == 0xFF) {   // the end of a round: the initiator's name
            peer_.nickname = d.nickname;
            peer_.saddr = d.saddr;
            answered_ = false;
            return;
        }
        if (answered_ && answeredTo_ == d.saddr) return;
        Discovery me;
        me.saddr = cfg_.address;
        me.daddr = d.saddr;
        me.slotsCode = d.slotsCode;
        me.slot = d.slot;
        me.hints[0] = cfg_.hints[0];
        me.hints[1] = cfg_.hints[1];
        me.nickname = cfg_.nickname;
        out_.push_back(xidFrame(false, me, true));
        answered_ = true;
        answeredTo_ = d.saddr;
        return;
    }
    if (f[0] == kBroadcastCmd && (c & ~kPF) == kSnrm) {
        if (f.size() < 11 || le32(f, 6) != cfg_.address) return;
        Params theirs;
        parseParams(f.data() + 11, f.size() - 11, theirs);
        if (!(theirs.baud & cfg_.params.baud)) {
            emit((uint8_t)(f[10] & 0xFE), kDm | kPF);
            return;
        }
        peer_.saddr = le32(f, 2);
        ca_ = f[10] & 0xFE;
        negotiate(theirs);
        Bytes info;
        putLe32(info, cfg_.address);
        putLe32(info, peer_.saddr);
        const Bytes p = encodeParams(cfg_.params);
        info.insert(info.end(), p.begin(), p.end());
        emit(ca_, kUa | kPF, info);
        if (state_ == State::Connected) tx_.clear();   // a reset: start over
        state_ = State::Connected;
        vs_ = vr_ = 0;
        wantDisc_ = false;
        lastHeard_ = now;
        return;
    }
    if (state_ != State::Connected || (f[0] & 0xFE) != ca_) return;
    lastHeard_ = now;
    const bool poll = (c & kPF) != 0;
    if (isI(c)) {
        const uint8_t ns = (c >> 1) & 7, nr = c >> 5;
        ackUpTo(nr);
        if (ns == vr_) {
            rx_.push_back(Bytes(f.begin() + 2, f.end()));
            vr_ = (vr_ + 1) & 7;
        }
    } else if (isS(c)) {
        ackUpTo(c >> 5);
    } else if ((c & ~kPF) == kDisc) {
        emit(ca_, kUa | kPF);
        state_ = State::Closed;
        return;
    }
    if (poll) respond();
}

} // namespace irlap
} // namespace beam
