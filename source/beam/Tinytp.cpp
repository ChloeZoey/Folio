#include "beam/Tinytp.hpp"

#include <algorithm>

namespace beam {

void Tinytp::onConnect(const Bytes& user)
{
    sendCredit_ = user.empty() ? 1 : (user[0] & 0x7F);
}

bool Tinytp::nextPdu(Bytes& pdu, size_t maxData)
{
    const int grant = std::min(owed_, 127);
    if (!pending_.empty() && sendCredit_ > 0) {
        const size_t n = std::min(pending_.size(), std::max<size_t>(maxData, 1));
        pdu.clear();
        pdu.push_back((uint8_t)grant);
        pdu.insert(pdu.end(), pending_.begin(), pending_.begin() + n);
        pending_.erase(pending_.begin(), pending_.begin() + n);
        sendCredit_--;
        remoteCredit_ += grant;
        owed_ -= grant;
        return true;
    }
    // A credit-only PDU when the peer is about to run dry.
    if (grant > 0 && remoteCredit_ <= 1) {
        pdu = Bytes{(uint8_t)grant};
        remoteCredit_ += grant;
        owed_ -= grant;
        return true;
    }
    return false;
}

void Tinytp::onPdu(const Bytes& pdu, Bytes& stream)
{
    if (pdu.empty()) return;
    sendCredit_ += pdu[0] & 0x7F;
    if (pdu.size() > 1) {
        stream.insert(stream.end(), pdu.begin() + 1, pdu.end());
        remoteCredit_--;
        owed_++;
    }
}

} // namespace beam
