#include "beam/Ias.hpp"

#include <algorithm>

namespace beam {
namespace ias {

Bytes query(const std::string& cls, const std::string& attr)
{
    Bytes b{(uint8_t)(kLast | kGetValueByClass)};
    const size_t cn = std::min<size_t>(cls.size(), 60), an = std::min<size_t>(attr.size(), 60);
    b.push_back((uint8_t)cn);
    b.insert(b.end(), cls.begin(), cls.begin() + cn);
    b.push_back((uint8_t)an);
    b.insert(b.end(), attr.begin(), attr.begin() + an);
    return b;
}

bool parseQuery(const Bytes& b, std::string& cls, std::string& attr)
{
    if (b.size() < 3 || (b[0] & 0x3F) != kGetValueByClass) return false;
    const size_t cn = b[1];
    if (2 + cn + 1 > b.size()) return false;
    cls.assign(b.begin() + 2, b.begin() + 2 + cn);
    const size_t an = b[2 + cn];
    if (3 + cn + an > b.size()) return false;
    attr.assign(b.begin() + 3 + cn, b.begin() + 3 + cn + an);
    return true;
}

Bytes response(const Answer& a, uint16_t objectId)
{
    Bytes b{(uint8_t)(kLast | kGetValueByClass), a.rc};
    if (a.rc != Success) return b;
    b.push_back(0x00);
    b.push_back(0x01);   // one object
    b.push_back((uint8_t)(objectId >> 8));
    b.push_back((uint8_t)objectId);
    b.push_back(a.type);
    if (a.type == 1) {
        for (int i = 3; i >= 0; i--) b.push_back((uint8_t)(a.integer >> (8 * i)));
    } else if (a.type == 3) {
        const size_t n = std::min<size_t>(a.text.size(), 255);
        b.push_back(0x00);   // ASCII
        b.push_back((uint8_t)n);
        b.insert(b.end(), a.text.begin(), a.text.begin() + n);
    }
    return b;
}

bool parseResponse(const Bytes& b, Answer& out)
{
    out = Answer();
    if (b.size() < 2 || (b[0] & 0x3F) != kGetValueByClass) return false;
    out.rc = b[1];
    if (out.rc != Success) return true;
    if (b.size() < 7) return false;
    const uint16_t count = (uint16_t)(b[2] << 8 | b[3]);
    if (count < 1) { out.rc = NoSuchAttribute; return true; }
    out.type = b[6];
    if (out.type == 1) {
        if (b.size() < 11) return false;
        out.integer = (uint32_t)b[7] << 24 | (uint32_t)b[8] << 16 | (uint32_t)b[9] << 8 | b[10];
    } else if (out.type == 3) {
        if (b.size() < 9 || 9 + (size_t)b[8] > b.size()) return false;
        out.text.assign(b.begin() + 9, b.begin() + 9 + b[8]);
    }
    return true;
}

Answer lookup(const std::string& cls, const std::string& attr, uint8_t obexLsap, const std::string& deviceName)
{
    Answer a;
    if (cls == "OBEX" || cls == "OBEX:IrXfer") {
        if (attr == "IrDA:TinyTP:LsapSel") { a.rc = Success; a.type = 1; a.integer = obexLsap; }
        else a.rc = NoSuchAttribute;
    } else if (cls == "Device") {
        if (attr == "DeviceName") { a.rc = Success; a.type = 3; a.text = deviceName; }
        else if (attr == "IrLMPSupport") { a.rc = Success; a.type = 3; a.text = std::string("\x01\x00\x00", 3); }
        else a.rc = NoSuchAttribute;
    }
    return a;
}

} // namespace ias
} // namespace beam
