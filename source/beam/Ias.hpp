#pragma once
// The IrLMP Information Access Service, just GetValueByClass (pure).
//   request:  0x84 (LST | GetValueByClass), len, class name, len, attribute
//   response: 0x84, return code (0 ok, 1 no such class, 2 no such
//             attribute), u16 count (big-endian), then per object a u16 id
//             and a value: 0 missing, 1 integer (u32 BE), 2 octets (u16 len),
//             3 user string (charset, u8 len)
// The Palm asks for the LSAP of class "OBEX" (or "OBEX:IrXfer") attribute
// "IrDA:TinyTP:LsapSel" before it beams to us; we ask it the same.

#include <cstdint>
#include <string>

#include "beam/Frame.hpp"

namespace beam {
namespace ias {

constexpr uint8_t kGetValueByClass = 0x04, kLast = 0x80, kAck = 0x40;
enum Rc : uint8_t { Success = 0, NoSuchClass = 1, NoSuchAttribute = 2 };

Bytes query(const std::string& cls, const std::string& attr);
bool parseQuery(const Bytes& b, std::string& cls, std::string& attr);

struct Answer {
    uint8_t rc = NoSuchClass;
    uint8_t type = 0;        // 1 integer, 3 string
    uint32_t integer = 0;
    std::string text;
};
Bytes response(const Answer& a, uint16_t objectId = 1);
bool parseResponse(const Bytes& b, Answer& out);

// Our server: OBEX ("OBEX", "OBEX:IrXfer") at `obexLsap`, and the device name.
Answer lookup(const std::string& cls, const std::string& attr, uint8_t obexLsap, const std::string& deviceName);

} // namespace ias
} // namespace beam
