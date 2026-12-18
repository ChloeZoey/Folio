#include "beam/IrPort.hpp"

#include <cstdlib>
#include <cstring>
#include <malloc.h>

namespace beam {

namespace {
// IRU:GetRecvTransferCount (0x00070000): bytes received by the current
// receive transfer.
Result recvCount(u32* out)
{
    u32* cmd = getThreadCommandBuffer();
    cmd[0] = IPC_MakeHeader(0x7, 0, 0);
    Result r = svcSendSyncRequest(iruGetServHandle());
    if (R_FAILED(r)) return r;
    *out = cmd[2];
    return (Result)cmd[1];
}
} // namespace

bool IrPort::open(Rate rate)
{
    close();
    shared_ = (u32*)memalign(0x1000, kShared);
    if (!shared_) { error_ = "Out of memory"; return false; }
    memset(shared_, 0, kShared);
    Result r = iruInit(shared_, kShared);
    if (R_FAILED(r)) {
        bool n3ds = false;
        APT_CheckNew3DS(&n3ds);
        if (n3ds) {   // ir:rst holds the IR module: let go of the C-stick while beaming
            irrstExit();
            closedIrrst_ = true;
            r = iruInit(shared_, kShared);
        }
    }
    if (R_FAILED(r)) {
        if (closedIrrst_) { irrstInit(); closedIrrst_ = false; }
        free(shared_);
        shared_ = nullptr;
        error_ = "The infrared port is busy";
        return false;
    }
    open_ = true;
    // No IRU_SetIRLEDState: 3dbrew documents only 1 (on), and the transfer
    // commands drive the LED themselves.
    if (R_FAILED(IRU_SetBitRate(rate))) { close(); error_ = "Couldn't set the infrared speed"; return false; }
    if (!startRecv()) { close(); error_ = "Couldn't listen on the infrared port"; return false; }
    return true;
}

void IrPort::close()
{
    if (open_) {
        stopRecv();
        iruExit();
        open_ = false;
    }
    if (shared_) {
        free(shared_);
        shared_ = nullptr;
    }
    if (closedIrrst_) {
        irrstInit();
        closedIrrst_ = false;
    }
}

bool IrPort::startRecv()
{
    consumed_ = 0;
    receiving_ = R_SUCCEEDED(IRU_StartRecvTransfer(kShared, 1));
    return receiving_;
}

void IrPort::stopRecv()
{
    if (!receiving_) return;
    u32 n = 0;
    IRU_WaitRecvTransfer(&n);   // cancels it
    receiving_ = false;
}

size_t IrPort::read(uint8_t* buf, size_t max)
{
    if (!open_) return 0;
    u32 total = 0;
    if (!receiving_ || R_FAILED(recvCount(&total))) {
        // The transfer stopped (an error ends it): start a new one.
        stopRecv();
        startRecv();
        return 0;
    }
    if (total < consumed_) consumed_ = 0;
    if (total - consumed_ > kShared) {   // overrun: keep the newest bytes
        lost_ += total - consumed_ - kShared;
        consumed_ = total - kShared;
    }
    const uint8_t* ring = (const uint8_t*)shared_;
    size_t n = 0;
    while (consumed_ < total && n < max) buf[n++] = ring[consumed_++ % kShared];
    return n;
}

bool IrPort::write(const uint8_t* p, size_t n)
{
    if (!open_) return false;
    stopRecv();
    bool ok = true;
    while (n && ok) {
        const u32 part = n > 0x800 ? 0x800 : (u32)n;
        ok = R_SUCCEEDED(IRU_StartSendTransfer((u8*)p, part)) && R_SUCCEEDED(IRU_WaitSendTransfer());
        p += part;
        n -= part;
    }
    startRecv();
    return ok;
}

} // namespace beam
