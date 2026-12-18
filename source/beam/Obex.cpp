#include "beam/Obex.hpp"

#include <algorithm>

namespace beam {
namespace obex {

const Header* Packet::find(uint8_t id) const
{
    for (const Header& h : headers) if (h.id == id) return &h;
    return nullptr;
}

Bytes encode(const Packet& p, bool connectFields)
{
    Bytes b{p.code, 0, 0};
    if (connectFields) {
        b.push_back(kVersion);
        b.push_back(0x00);
        b.push_back((uint8_t)(p.maxPacket >> 8));
        b.push_back((uint8_t)p.maxPacket);
    }
    for (const Header& h : p.headers) {
        b.push_back(h.id);
        switch (h.id >> 6) {
        case 0:
        case 1: {
            const size_t len = 3 + h.bytes.size();
            b.push_back((uint8_t)(len >> 8));
            b.push_back((uint8_t)len);
            b.insert(b.end(), h.bytes.begin(), h.bytes.end());
            break;
        }
        case 2: b.push_back((uint8_t)h.value); break;
        default: for (int i = 3; i >= 0; i--) b.push_back((uint8_t)(h.value >> (8 * i))); break;
        }
    }
    b[1] = (uint8_t)(b.size() >> 8);
    b[2] = (uint8_t)b.size();
    return b;
}

bool parse(const Bytes& b, bool connectFields, Packet& out)
{
    out = Packet();
    if (b.size() < 3) return false;
    const size_t len = (size_t)(b[1] << 8 | b[2]);
    if (len != b.size()) return false;
    out.code = b[0];
    size_t i = 3;
    if (connectFields) {
        if (b.size() < 7) return false;
        out.maxPacket = (uint16_t)(b[5] << 8 | b[6]);
        i = 7;
    }
    while (i < b.size()) {
        Header h;
        h.id = b[i++];
        switch (h.id >> 6) {
        case 0:
        case 1: {
            if (i + 2 > b.size()) return false;
            const size_t hl = (size_t)(b[i] << 8 | b[i + 1]);
            if (hl < 3 || i - 1 + hl > b.size()) return false;
            h.bytes.assign(b.begin() + i + 2, b.begin() + i - 1 + hl);
            i += hl - 1;
            break;
        }
        case 2:
            if (i >= b.size()) return false;
            h.value = b[i++];
            break;
        default:
            if (i + 4 > b.size()) return false;
            h.value = (uint32_t)b[i] << 24 | (uint32_t)b[i + 1] << 16 | (uint32_t)b[i + 2] << 8 | b[i + 3];
            i += 4;
            break;
        }
        out.headers.push_back(std::move(h));
    }
    return true;
}

Header textHeader(uint8_t id, const std::string& s)
{
    Header h;
    h.id = id;
    for (size_t i = 0; i < s.size();) {   // UTF-8 to UTF-16BE (BMP; others become '?')
        const unsigned char c = (unsigned char)s[i];
        unsigned cp = '?';
        int len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 1;
        if (i + len > s.size()) len = 1;
        if (len == 1) cp = c < 0x80 ? c : '?';
        else if (len == 2) cp = (c & 0x1F) << 6 | (s[i + 1] & 0x3F);
        else if (len == 3) cp = (c & 0x0F) << 12 | (s[i + 1] & 0x3F) << 6 | (s[i + 2] & 0x3F);
        i += len;
        h.bytes.push_back((uint8_t)(cp >> 8));
        h.bytes.push_back((uint8_t)cp);
    }
    h.bytes.push_back(0);
    h.bytes.push_back(0);
    return h;
}

Header bytesHeader(uint8_t id, const Bytes& b)
{
    Header h;
    h.id = id;
    h.bytes = b;
    return h;
}

Header u32Header(uint8_t id, uint32_t v)
{
    Header h;
    h.id = id;
    h.value = v;
    return h;
}

std::string headerText(const Header& h)
{
    std::string o;
    if ((h.id >> 6) == 1) {   // a byte sequence (Type): ASCII up to the NUL
        for (uint8_t c : h.bytes) { if (!c) break; o += (char)c; }
        return o;
    }
    for (size_t i = 0; i + 1 < h.bytes.size(); i += 2) {
        unsigned cp = (unsigned)(h.bytes[i] << 8 | h.bytes[i + 1]);
        if (!cp) break;
        if (cp >= 0xD800 && cp < 0xE000) cp = 0xFFFD;
        if (cp < 0x80) o += (char)cp;
        else if (cp < 0x800) { o += (char)(0xC0 | cp >> 6); o += (char)(0x80 | (cp & 0x3F)); }
        else { o += (char)(0xE0 | cp >> 12); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
    }
    return o;
}

bool Reader::next(Bytes& packet, bool& bad)
{
    bad = false;
    if (buf_.size() < 3) return false;
    const size_t len = (size_t)(buf_[1] << 8 | buf_[2]);
    if (len < 3 || len > max_) { bad = true; buf_.clear(); return false; }
    if (buf_.size() < len) return false;
    packet.assign(buf_.begin(), buf_.begin() + len);
    buf_.erase(buf_.begin(), buf_.begin() + len);
    return true;
}

// ------------------------------------------------------------------ client
void Client::start()
{
    Packet p;
    p.code = Connect;
    p.maxPacket = ourMax_;
    out_.push_back(encode(p, true));
}

bool Client::takePacket(Bytes& out)
{
    if (out_.empty()) return false;
    out = std::move(out_.front());
    out_.pop_front();
    return true;
}

void Client::sendPut()
{
    Packet p;
    if (first_) {
        p.headers.push_back(textHeader(Name, obj_.name));
        if (!obj_.description.empty()) p.headers.push_back(textHeader(Description, obj_.description));
        if (!obj_.type.empty()) {
            Bytes t(obj_.type.begin(), obj_.type.end());
            t.push_back(0);
            p.headers.push_back(bytesHeader(Type, t));
        }
        p.headers.push_back(u32Header(Length, (uint32_t)obj_.body.size()));
        if (obj_.creator) p.headers.push_back(u32Header(CreatorId, obj_.creator));
        first_ = false;
    }
    size_t used = 3;
    for (const Header& h : p.headers) used += (h.id >> 6) <= 1 ? 3 + h.bytes.size() : (h.id >> 6) == 2 ? 2 : 5;
    const size_t room = peerMax_ > used + 3 ? peerMax_ - used - 3 : 0;
    const size_t n = std::min(room, obj_.body.size() - offset_);
    const bool last = offset_ + n >= obj_.body.size();
    p.headers.push_back(bytesHeader(last ? EndOfBody : Body, Bytes(obj_.body.begin() + offset_, obj_.body.begin() + offset_ + n)));
    offset_ += n;
    p.code = last ? PutFinal : Put;
    finalSent_ = last;
    out_.push_back(encode(p, false));
}

void Client::onPacket(const Bytes& b)
{
    Packet p;
    switch (state_) {
    case State::Connecting:
        if (!parse(b, true, p)) { state_ = State::Failed; return; }
        if (p.code != Success) { refusal_ = p.code; state_ = State::Failed; return; }
        peerMax_ = std::max<uint16_t>(255, std::min<uint16_t>(p.maxPacket, 0x2000));
        state_ = State::Putting;
        sendPut();
        return;
    case State::Putting:
        if (!parse(b, false, p)) { state_ = State::Failed; return; }
        if (p.code == Continue && !finalSent_) { sendPut(); return; }
        if (p.code == Success && finalSent_) {
            state_ = State::Disconnecting;
            Packet d;
            d.code = Disconnect;
            out_.push_back(encode(d, false));
            return;
        }
        refusal_ = p.code;
        state_ = State::Failed;
        {   // say goodbye anyway
            Packet d;
            d.code = Disconnect;
            out_.push_back(encode(d, false));
        }
        return;
    case State::Disconnecting:
        state_ = State::Done;
        return;
    default: return;
    }
}

// ------------------------------------------------------------------ server
void Server::reply(uint8_t code, bool connect)
{
    Packet p;
    p.code = code;
    p.maxPacket = ourMax_;
    out_.push_back(encode(p, connect));
}

bool Server::takePacket(Bytes& out)
{
    if (out_.empty()) return false;
    out = std::move(out_.front());
    out_.pop_front();
    return true;
}

bool Server::takeObject(Object& out)
{
    if (done_.empty()) return false;
    out = std::move(done_.front());
    done_.pop_front();
    return true;
}

void Server::onPacket(const Bytes& b)
{
    if (b.empty()) return;
    const uint8_t op = b[0];
    Packet p;
    if (op == Connect) {
        if (!parse(b, true, p)) { reply(BadRequest, true); return; }
        reply(Success, true);
        return;
    }
    if (!parse(b, false, p)) { reply(BadRequest); return; }
    if (op == Disconnect) { disconnected_ = true; reply(Success); return; }
    if (op == Abort) { inPut_ = rejecting_ = false; reply(Success); return; }
    if (op != Put && op != PutFinal) { reply(BadRequest); return; }
    if (!inPut_) {
        inPut_ = true;
        rejecting_ = false;
        cur_ = Object();
        expected_ = 0;
    }
    for (const Header& h : p.headers) {
        switch (h.id) {
        case Name: cur_.name = headerText(h).substr(0, 200); break;
        case Type: cur_.type = headerText(h).substr(0, 100); break;
        case Description: cur_.description = headerText(h).substr(0, 200); break;
        case CreatorId: cur_.creator = h.value; break;
        case Length:
            expected_ = h.value;
            if (h.value > maxObject_) rejecting_ = true;
            break;
        case Body:
        case EndOfBody:
            if (cur_.body.size() + h.bytes.size() > maxObject_) rejecting_ = true;
            else if (!rejecting_) cur_.body.append(h.bytes.begin(), h.bytes.end());
            break;
        default: break;
        }
    }
    if (rejecting_) {   // refuse now; the client stops sending this object
        refused_++;
        inPut_ = false;
        cur_ = Object();
        reply(TooLarge);
        return;
    }
    if (op == Put) { reply(Continue); return; }
    inPut_ = false;
    done_.push_back(std::move(cur_));
    cur_ = Object();
    reply(Success);
}

} // namespace obex
} // namespace beam
