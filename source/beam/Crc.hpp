#pragma once
// Checksums for Beam (pure; host-tested in tests/beam_test.cpp).
//  - crc32: IEEE 802.3 (zlib's), guarding Folio-to-Folio frames and items.
//  - fcs16: the IrDA SIR frame check sequence, CRC-16/CCITT reflected
//    (poly 0x8408, init 0xFFFF, final xor 0xFFFF), sent low byte first. A
//    frame with its FCS appended checks to the residue 0xF0B8.

#include <cstddef>
#include <cstdint>

namespace beam {

uint32_t crc32(const uint8_t* data, size_t n, uint32_t crc = 0);
uint16_t fcs16(const uint8_t* data, size_t n);
constexpr uint16_t kFcsGood = 0xF0B8;   // fcs16 state over data + FCS, before the final xor
bool fcsOk(const uint8_t* frameWithFcs, size_t n);

} // namespace beam
