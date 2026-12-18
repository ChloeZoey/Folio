#include "beam/Irlmp.hpp"

namespace beam {
namespace irlmp {

Bytes encode(const Pdu& p)
{
    Bytes b{(uint8_t)((p.control ? 0x80 : 0) | (p.dlsap & 0x7F)), (uint8_t)(p.slsap & 0x7F)};
    if (p.control) {
        b.push_back(p.op);
        b.push_back(p.param);
    }
    b.insert(b.end(), p.data.begin(), p.data.end());
    return b;
}

bool decode(const Bytes& b, Pdu& out)
{
    if (b.size() < 2) return false;
    out = Pdu();
    out.control = (b[0] & 0x80) != 0;
    out.dlsap = b[0] & 0x7F;
    out.slsap = b[1] & 0x7F;
    size_t at = 2;
    if (out.control) {
        if (b.size() < 3) return false;
        out.op = b[2];
        // Connect, confirm and disconnect carry a parameter byte; it's
        // optional on the wire for confirm in some stacks.
        if (b.size() >= 4) out.param = b[3];
        at = b.size() >= 4 ? 4 : 3;
    }
    out.data.assign(b.begin() + at, b.end());
    return true;
}

} // namespace irlmp
} // namespace beam
