#include "beam/Uds.hpp"

#include <cstdlib>
#include <cstring>

namespace beam {

namespace {
constexpr u8 kChannel = 1;
const char kMagic[4] = {'F', 'B', 'M', '1'};
} // namespace

bool UdsLink::host(const std::string& pass, const std::string& name)
{
    close();
    if (R_FAILED(udsInit(0x3000, nullptr))) { error_ = "Local wireless isn't available (is wireless on?)"; return false; }
    inited_ = true;
    udsNetworkStruct net;
    udsGenerateDefaultNetworkStruct(&net, kWlanCommId, 0, 2);
    if (R_FAILED(udsCreateNetwork(&net, pass.data(), pass.size(), &bind_, kChannel, UDS_DEFAULT_RECVBUFSIZE))) {
        error_ = "Couldn't start local wireless";
        close();
        return false;
    }
    state_ = Host;
    u8 app[0x14] = {0};
    memcpy(app, kMagic, 4);
    strncpy((char*)app + 4, name.c_str(), sizeof app - 5);
    udsSetApplicationData(app, sizeof app);
    return true;
}

bool UdsLink::join(const std::string& pass, bool& saw)
{
    saw = false;
    if (state_ != None) return true;
    if (!inited_) {
        if (R_FAILED(udsInit(0x3000, nullptr))) { error_ = "Local wireless isn't available (is wireless on?)"; return false; }
        inited_ = true;
    }
    const size_t bufSize = 0x4000;
    void* buf = malloc(bufSize);
    if (!buf) return false;
    udsNetworkScanInfo* nets = nullptr;
    size_t count = 0;
    const Result r = udsScanBeacons(buf, bufSize, &nets, &count, kWlanCommId, 0, nullptr, false);
    free(buf);
    if (R_FAILED(r)) {
        if (nets) free(nets);
        return false;
    }
    bool joined = false;
    for (size_t i = 0; i < count && !joined; i++) {
        u8 app[0x14];
        size_t got = 0;
        if (R_FAILED(udsGetNetworkStructApplicationData(&nets[i].network, app, sizeof app, &got)) || got < 4 ||
            memcmp(app, kMagic, 4) != 0)
            continue;
        saw = true;
        // A wrong passphrase simply fails to connect. The bind accepts data
        // from any node (the host replies by broadcast).
        joined = R_SUCCEEDED(udsConnectNetwork(&nets[i].network, pass.data(), pass.size(), &bind_, UDS_BROADCAST_NETWORKNODEID,
                                               UDSCONTYPE_Client, kChannel, UDS_DEFAULT_RECVBUFSIZE));
    }
    if (nets) free(nets);
    if (joined) state_ = Client;
    return joined;
}

void UdsLink::close()
{
    if (state_ == Host) {
        udsDestroyNetwork();
        udsUnbind(&bind_);
    } else if (state_ == Client) {
        udsDisconnectNetwork();
        udsUnbind(&bind_);
    }
    state_ = None;
    if (inited_) {
        udsExit();
        inited_ = false;
    }
}

bool UdsLink::send(const Bytes& b)
{
    if (state_ == None || b.empty() || b.size() > UDS_DATAFRAME_MAXSIZE) return false;
    const u16 to = state_ == Host ? UDS_BROADCAST_NETWORKNODEID : UDS_HOST_NETWORKNODEID;
    const Result r = udsSendTo(to, kChannel, UDS_SENDFLAG_Default, b.data(), b.size());
    return !(R_FAILED(r) && (u32)r != 0xC86113F0);   // that one: nobody to send to yet
}

bool UdsLink::receive(Bytes& out)
{
    if (state_ == None) return false;
    out.resize(UDS_DATAFRAME_MAXSIZE);
    size_t got = 0;
    u16 from = 0;
    if (R_FAILED(udsPullPacket(&bind_, out.data(), out.size(), &got, &from)) || !got) return false;
    out.resize(got);
    return true;
}

bool UdsLink::peerPresent()
{
    udsConnectionStatus st;
    if (state_ == None || R_FAILED(udsGetConnectionStatus(&st))) return false;
    return st.total_nodes >= 2;
}

} // namespace beam
