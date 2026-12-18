#pragma once
// Local wireless between two 3DS consoles (UDS, "local play"; 3DS only).
//
// The sender hosts a network and the receiver joins it. Folio's networks use
// wlancommID 0x0F7C3A42: Folio's title unique ID (0xF7C3A, see meta/cia.rsf)
// shifted left a byte, plus 'B' for Beam, so no other software's networks
// show up. The network's passphrase comes from the 6-digit code on the
// sender's screen (FolioLink deriveCodeKeys): without the right code the
// receiver can't even join, and the link is encrypted with it. The beacon's
// application data carries "FBM1" and the sender's name, nothing secret.
//
// Use from one thread only (Beam's worker).

#include <3ds.h>
#include <string>

#include "beam/Frame.hpp"

namespace beam {

constexpr u32 kWlanCommId = 0x0F7C3A42;

class UdsLink {
public:
    ~UdsLink() { close(); }
    bool host(const std::string& passphrase, const std::string& name);
    // One scan; joins the first Folio network that takes the passphrase.
    // False if none did (`sawNetworks` says whether any Folio sender was there).
    bool join(const std::string& passphrase, bool& sawNetworks);
    void close();

    bool send(const Bytes& b);
    bool receive(Bytes& out);   // one packet, if any
    bool connected() const { return state_ != None; }
    bool peerPresent();         // host: someone joined; client: still joined
    const char* error() const { return error_; }

private:
    enum State { None, Host, Client } state_ = None;
    bool inited_ = false;
    udsBindContext bind_;
    const char* error_ = "";
};

} // namespace beam
