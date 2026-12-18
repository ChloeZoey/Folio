#pragma once
// IrOBEX 1.2, the part that moves one object (pure; host-tested).
//
// Packets: opcode, u16 length (big-endian, the whole packet), then for
// CONNECT (request and response) version 0x10, flags, u16 max packet size,
// then headers. Header ids carry their encoding in the top two bits: 00 a
// UTF-16BE string (u16 length, NUL-terminated), 01 bytes (u16 length), 10
// one byte, 11 four bytes. We use Name (0x01), Type (0x42), Length (0xC3),
// Body (0x48), End-of-Body (0x49), Description (0x05) and Palm's Creator ID
// (0xCF: "addr", "date", "memo"), which Palm OS sends and uses.
//
// The client CONNECTs, PUTs the object (Name, Length, Creator ID, then Body
// pieces sized to the peer's max packet, the last in a final PUT with
// End-of-Body) and DISCONNECTs. The server answers Continue (0x90) or
// Success (0xA0), refuses objects over its size limit (0xCD) and hands over
// each complete object. Packets travel over TinyTP as a byte stream:
// Reader cuts them out again.

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "beam/Frame.hpp"

namespace beam {
namespace obex {

enum Op : uint8_t { Connect = 0x80, Disconnect = 0x81, Put = 0x02, PutFinal = 0x82, Abort = 0xFF };
enum Rsp : uint8_t { Continue = 0x90, Success = 0xA0, BadRequest = 0xC0, Forbidden = 0xC3,
                     NotAcceptable = 0xC6, TooLarge = 0xCD, Unavailable = 0xD3 };
enum Hi : uint8_t { Name = 0x01, Description = 0x05, Type = 0x42, Time = 0x44, Body = 0x48, EndOfBody = 0x49,
                    Count = 0xC0, Length = 0xC3, CreatorId = 0xCF };
constexpr uint8_t kVersion = 0x10;

struct Header {
    uint8_t id = 0;
    Bytes bytes;          // strings (as UTF-16BE) and byte sequences
    uint32_t value = 0;   // 1- and 4-byte headers
};

struct Packet {
    uint8_t code = 0;
    uint16_t maxPacket = 0;   // CONNECT only
    std::vector<Header> headers;
    const Header* find(uint8_t id) const;
};

Bytes encode(const Packet& p, bool connectFields);
// `connectFields`: the packet has CONNECT's version/flags/max-size bytes
// (a CONNECT request, or the response to one).
bool parse(const Bytes& b, bool connectFields, Packet& out);

Header textHeader(uint8_t id, const std::string& utf8);    // UTF-16BE, NUL-terminated
Header bytesHeader(uint8_t id, const Bytes& b);
Header u32Header(uint8_t id, uint32_t v);
std::string headerText(const Header& h);                    // back to UTF-8
inline uint32_t fourCC(const char* s) { return (uint32_t)s[0] << 24 | (uint32_t)s[1] << 16 | (uint32_t)s[2] << 8 | (uint32_t)s[3]; }

// Cuts packets out of a byte stream.
class Reader {
public:
    explicit Reader(size_t maxPacket = 0xFFFF) : max_(maxPacket) {}
    void feed(const Bytes& b) { buf_.insert(buf_.end(), b.begin(), b.end()); }
    Bytes& buffer() { return buf_; }
    // A whole packet, or false. Sets `bad` on a length that can't be right.
    bool next(Bytes& packet, bool& bad);

private:
    size_t max_;
    Bytes buf_;
};

struct Object {
    std::string name;          // "Ada Lovelace.vcf"
    std::string type;          // MIME type, "" if none was sent
    uint32_t creator = 0;      // Palm creator ID, 0 if none
    std::string description;
    std::string body;
};

class Client {
public:
    enum class State { Connecting, Putting, Disconnecting, Done, Failed };
    Client(const Object& o, uint16_t ourMax = 2048) : obj_(o), ourMax_(ourMax) {}

    void start();
    void onPacket(const Bytes& packet);
    bool takePacket(Bytes& out);

    State state() const { return state_; }
    uint8_t refusal() const { return refusal_; }   // the response code if the PUT was refused
    size_t sent() const { return offset_; }

private:
    void sendPut();
    Object obj_;
    uint16_t ourMax_, peerMax_ = 255;
    State state_ = State::Connecting;
    std::deque<Bytes> out_;
    size_t offset_ = 0;
    bool first_ = true, finalSent_ = false;
    uint8_t refusal_ = 0;
};

class Server {
public:
    Server(size_t maxObject, uint16_t ourMax = 2048) : maxObject_(maxObject), ourMax_(ourMax) {}

    void onPacket(const Bytes& packet);
    bool takePacket(Bytes& out);
    bool takeObject(Object& out);
    bool disconnected() const { return disconnected_; }
    int refused() const { return refused_; }
    size_t receivedBytes() const { return cur_.body.size(); }
    size_t expectedBytes() const { return expected_; }

private:
    void reply(uint8_t code, bool connect = false);
    size_t maxObject_;
    uint16_t ourMax_;
    bool inPut_ = false, rejecting_ = false, disconnected_ = false;
    size_t expected_ = 0;
    Object cur_;
    std::deque<Object> done_;
    std::deque<Bytes> out_;
    int refused_ = 0;
};

} // namespace obex
} // namespace beam
