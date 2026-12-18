#pragma once
// IrLMP 1.1 LM-PDUs (pure). Each IrLAP I-frame carries one:
//   byte 0: C (0x80: control) | destination LSAP-SEL
//   byte 1: source LSAP-SEL
//   control: byte 2 opcode (0x80 = confirm), byte 3 parameter, user data
// LSAP 0 is the IAS server (Ias.hpp). Connect requests to it carry no user
// data; to OBEX they carry the TinyTP connect parameters (Tinytp.hpp).

#include <cstdint>

#include "beam/Frame.hpp"

namespace beam {
namespace irlmp {

enum Op : uint8_t { Connect = 0x01, ConnectConfirm = 0x81, Disconnect = 0x02, AccessMode = 0x03 };
enum Reason : uint8_t { UserRequest = 0x01, NoSuchLsap = 0x06, ConnectFailed = 0x07 };
constexpr uint8_t kIasLsap = 0x00;

struct Pdu {
    bool control = false;
    uint8_t dlsap = 0, slsap = 0;
    uint8_t op = 0, param = 0;   // control only
    Bytes data;                  // user data
};

Bytes encode(const Pdu& p);
bool decode(const Bytes& b, Pdu& out);

inline Pdu connect(uint8_t dlsap, uint8_t slsap, const Bytes& user = Bytes()) { return {true, dlsap, slsap, Connect, 0, user}; }
inline Pdu confirm(uint8_t dlsap, uint8_t slsap, const Bytes& user = Bytes()) { return {true, dlsap, slsap, ConnectConfirm, 0, user}; }
inline Pdu disconnect(uint8_t dlsap, uint8_t slsap, uint8_t reason = UserRequest) { return {true, dlsap, slsap, Disconnect, reason, Bytes()}; }
inline Pdu data(uint8_t dlsap, uint8_t slsap, const Bytes& d) { return {false, dlsap, slsap, 0, 0, d}; }

} // namespace irlmp
} // namespace beam
