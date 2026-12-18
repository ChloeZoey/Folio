#include "beam/Crc.hpp"

namespace beam {

uint32_t crc32(const uint8_t* data, size_t n, uint32_t crc)
{
    crc = ~crc;
    for (size_t i = 0; i < n; i++) {
        crc ^= data[i];
        for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
    }
    return ~crc;
}

namespace {
uint16_t fcsRun(const uint8_t* data, size_t n)
{
    uint16_t f = 0xFFFF;
    for (size_t i = 0; i < n; i++) {
        f ^= data[i];
        for (int k = 0; k < 8; k++) f = (uint16_t)((f >> 1) ^ (0x8408 & (0u - (f & 1))));
    }
    return f;
}
} // namespace

uint16_t fcs16(const uint8_t* data, size_t n) { return (uint16_t)~fcsRun(data, n); }

bool fcsOk(const uint8_t* frame, size_t n) { return n >= 2 && fcsRun(frame, n) == kFcsGood; }

} // namespace beam
