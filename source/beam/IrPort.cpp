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
// IRU:GetTransferState (0x000F0000): 1 = ready, 2 = sending (per 3DSir's
// notes; not wrapped by libctru).
Result transferState(u8* out)
{
    u32* cmd = getThreadCommandBuffer();
    cmd[0] = IPC_MakeHeader(0xF, 0, 0);
    Result r = svcSendSyncRequest(iruGetServHandle());
    if (R_FAILED(r)) return r;
    *out = (u8)cmd[2];
    return (Result)cmd[1];
}

u32 baudOf(IrPort::Rate r)
{
    switch (r) {
    case IrPort::Bps115200: return 115200;
    case IrPort::Bps96000: return 96000;
    default: return 9600;
    }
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
    pendingLen_ = pendingAt_ = 0;
    heard_ = lost_ = 0;
    // No IRU_SetIRLEDState: 3dbrew documents only 1 (on), and the transfer
    // commands drive the LED themselves.
    if (R_FAILED(IRU_SetBitRate(rate))) { close(); error_ = "Couldn't set the infrared speed"; return false; }
    baud_ = baudOf(rate);
    if (R_FAILED(IRU_GetSendFinishedEvent(&sendDone_))) sendDone_ = 0;
    if (!startRecv()) { close(); error_ = "Couldn't listen on the infrared port"; return false; }
    return true;
}

void IrPort::close()
{
    if (open_) {
        stopRecv();
        if (sendDone_) { svcCloseHandle(sendDone_); sendDone_ = 0; }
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
    u32 live = 0;
    if (R_FAILED(recvCount(&live))) live = 0;
    u32 n = 0;
    IRU_WaitRecvTransfer(&n);   // cancels it
    receiving_ = false;
    // Keep what arrived but wasn't read yet: the next receive starts over at
    // the front of the buffer and would write over it. (This lost the
    // Palm's answer, which comes right after each discovery frame we send.)
    u32 total = n > live ? n : live;
    if (total < consumed_) return;
    if (total - consumed_ > kShared) {
        lost_ += total - consumed_ - kShared;
        consumed_ = total - kShared;
    }
    const uint8_t* ring = (const uint8_t*)shared_;
    // Unread pending bytes stay in front of these.
    if (pendingAt_ > 0) {
        memmove(pending_, pending_ + pendingAt_, pendingLen_ - pendingAt_);
        pendingLen_ -= pendingAt_;
        pendingAt_ = 0;
    }
    while (consumed_ < total) {
        if (pendingLen_ >= kShared) { lost_ += total - consumed_; break; }
        pending_[pendingLen_++] = ring[consumed_++ % kShared];
        heard_++;
    }
}

size_t IrPort::read(uint8_t* buf, size_t max)
{
    if (!open_) return 0;
    if (pendingAt_ < pendingLen_) {
        size_t n = 0;
        while (pendingAt_ < pendingLen_ && n < max) buf[n++] = pending_[pendingAt_++];
        if (pendingAt_ == pendingLen_) pendingAt_ = pendingLen_ = 0;
        return n;
    }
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
    heard_ += n;
    return n;
}

bool IrPort::write(const uint8_t* p, size_t n)
{
    if (!open_) return false;
    stopRecv();
    bool ok = true;
    while (n && ok) {
        const u32 part = n > 0x800 ? 0x800 : (u32)n;
        ok = sendChunk(p, part);
        p += part;
        n -= part;
    }
    startRecv();
    return ok;
}

// Sends one transfer and returns once it is out on the air.
bool IrPort::sendChunk(const uint8_t* p, u32 n)
{
    u8 state = 0;
    if (R_SUCCEEDED(transferState(&state)) && state == 2) IRU_WaitSendTransfer();   // a stuck earlier one
    if (sendDone_) svcClearEvent(sendDone_);
    const u64 t0 = svcGetSystemTick();
    if (R_FAILED(IRU_StartSendTransfer((u8*)p, n))) return false;
    // 10 bits a byte on the line, plus room for the module's own delays.
    const u64 limitMs = (u64)n * 10 * 1000 / baud_ + 200;
    if (sendDone_) svcWaitSynchronization(sendDone_, (s64)limitMs * 1000000LL);
    // Don't trust the event alone: wait for the state to leave "sending".
    while (R_SUCCEEDED(transferState(&state)) && state == 2) {
        const u64 ms = (svcGetSystemTick() - t0) * 1000 / SYSCLOCK_ARM11;
        if (ms > limitMs) {   // all out by now; only the bookkeeping is stuck
            IRU_WaitSendTransfer();
            break;
        }
        svcSleepThread(1000000LL);
    }
    return true;
}

} // namespace beam
