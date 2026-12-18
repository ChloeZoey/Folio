#include "qr/QrCamera.hpp"

#include <algorithm>
#include <cstring>

namespace {
constexpr int kTexW = 512, kTexH = 256;
constexpr size_t kRawBytes = (size_t)QrCamera::kW * QrCamera::kH * 2;
constexpr size_t kTexBytes = (size_t)kTexW * kTexH * 2;
constexpr s64 kWaitNs = 100 * 1000000LL;
constexpr int kNoFrameTimeouts = 40;   // 4 s without a frame: the camera isn't working
constexpr s64 kFakeFrameNs = 66 * 1000000LL;

struct Guard {
    explicit Guard(LightLock& l) : l_(l) { LightLock_Lock(&l_); }
    ~Guard() { LightLock_Unlock(&l_); }
    LightLock& l_;
};

// Where a pixel of the 400x240 frame goes in the tiled 512x256 texture: 8x8
// tiles in rows, Morton order inside a tile, the image's top row at the
// texture's top (v = 1, the first rows in memory).
struct Swizzle {
    u32 row[QrCamera::kH];
    u32 col[QrCamera::kW];
    Swizzle()
    {
        for (int x = 0; x < QrCamera::kW; x++)
            col[x] = (u32)((x >> 3) * 64 + ((x & 1) | ((x & 2) << 1) | ((x & 4) << 2)));
        for (int y = 0; y < QrCamera::kH; y++) {
            const int ty = y;
            row[y] = (u32)((ty >> 3) * (kTexW / 8) * 64 + (((ty & 1) << 1) | ((ty & 2) << 2) | ((ty & 4) << 3)));
        }
    }
};
const Swizzle& swizzle()
{
    static const Swizzle s;
    return s;
}
} // namespace

QrCamera::QrCamera()
{
    LightLock_Init(&lock_);
    LightEvent_Init(&wake_, RESET_ONESHOT);
    ::aptHook(&hook_, aptHook, this);
    hooked_ = true;
}

QrCamera::~QrCamera()
{
    if (hooked_) aptUnhook(&hook_);
    stop();
    if (raw_) linearFree(raw_);
    for (int i = 1; i < 3; i++)
        if (bufs_[i]) linearFree(bufs_[i]);
    if (texOk_) {
        tex_.data = texOwnData_;
        C3D_TexDelete(&tex_);
    }
}

void QrCamera::setFake(const std::vector<uint8_t>& modules, int size)
{
    fakeModules_ = modules;
    fakeSize_ = size;
}

void QrCamera::start()
{
    if (camThread_) return;
    away_ = false;
    quit_ = false;
    paused_ = false;
    decoding_ = false;
    {
        Guard g(lock_);
        shown_ = ready_ = -1;
        qrimg::wipe(result_.payload);
        haveResult_ = false;
    }
    // Buffers: kept between starts (wiped at each stop).
    if (!raw_) {
        raw_ = (uint16_t*)linearAlloc(kRawBytes);
        if (raw_) svcFlushProcessDataCache(CUR_PROCESS_HANDLE, (u32)raw_, kRawBytes);   // no dirty lines over the DMA target
    }
    if (!texOk_ && C3D_TexInit(&tex_, kTexW, kTexH, GPU_RGB565)) {
        texOk_ = true;
        texOwnData_ = tex_.data;
        C3D_TexSetFilter(&tex_, GPU_LINEAR, GPU_LINEAR);
        memset(tex_.data, 0, kTexBytes);
        sub_ = {(u16)kW, (u16)kH, 0.0f, 1.0f, kW / (float)kTexW, 1.0f - kH / (float)kTexH};
        image_ = {&tex_, &sub_};
        bufs_[0] = (uint16_t*)texOwnData_;
        bufs_[1] = (uint16_t*)linearAlloc(kTexBytes);
        bufs_[2] = (uint16_t*)linearAlloc(kTexBytes);
    }
    if (scratch_.empty()) scratch_.resize(qrimg::evenLightScratch(kW, kH));
    if (!raw_ || !texOk_ || !bufs_[1] || !bufs_[2] || !decoder_.init(kW, kH)) {
        state_ = State::Failed;
        return;
    }
    decodes_ = 0;
    decodeUs_ = 0;
    state_ = State::Starting;

    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    // The camera thread just above the UI (each frame is a few ms of
    // copying); the decoder on the New 3DS's extra core if there is one,
    // otherwise just below the UI, taking the time the UI leaves.
    camThread_ = threadCreate(cameraMain, this, 16 * 1024, std::max(0x18, (int)prio - 1), -2, false);
    decThread_ = threadCreate(decoderMain, this, 64 * 1024, prio, 2, false);
    extraCore_ = decThread_ != nullptr;
    if (!decThread_) decThread_ = threadCreate(decoderMain, this, 64 * 1024, std::min(0x3F, (int)prio + 1), -2, false);
    if (!camThread_ || !decThread_) {
        stop();
        state_ = State::Failed;
    }
}

void QrCamera::stop()
{
    quit_ = true;
    LightEvent_Signal(&wake_);
    for (Thread* t : {&camThread_, &decThread_}) {
        if (!*t) continue;
        threadJoin(*t, U64_MAX);
        threadFree(*t);
        *t = nullptr;
    }
    if (state_ == State::Starting || state_ == State::Running) state_ = State::Off;
    wipeBuffers();
}

void QrCamera::wipeBuffers()
{
    // The frames and the grey image may show a secret (a 2FA key, a Wi-Fi password).
    if (raw_) qrimg::wipeBytes(raw_, kRawBytes);
    for (uint16_t* b : bufs_)
        if (b) {
            qrimg::wipeBytes(b, kTexBytes);
            GSPGPU_FlushDataCache(b, kTexBytes);
        }
    if (uint8_t* img = decoder_.image()) qrimg::wipeBytes(img, (size_t)decoder_.width() * decoder_.height());
    Guard g(lock_);
    shown_ = ready_ = -1;
    qrimg::wipe(result_.payload);
    haveResult_ = false;
}

void QrCamera::aptHook(APT_HookType hook, void* p)
{
    if (hook != APTHOOK_ONSUSPEND && hook != APTHOOK_ONSLEEP && hook != APTHOOK_ONEXIT) return;
    QrCamera* self = (QrCamera*)p;
    if (!self->camThread_) return;
    self->stop();          // the camera is the system's again while we're away
    self->away_ = true;
}

bool QrCamera::takeResult(qrimg::Result& out)
{
    Guard g(lock_);
    if (!haveResult_) return false;
    qrimg::wipe(out.payload);
    out.payload.swap(result_.payload);
    out.eci = result_.eci;
    out.version = result_.version;
    haveResult_ = false;
    return true;
}

void QrCamera::resumeDecoding() { paused_ = false; }

float QrCamera::decodeMs() const
{
    const int n = decodes_.load();
    return n ? (float)decodeUs_.load() / (float)n / 1000.0f : 0.0f;
}

void QrCamera::updateTexture()
{
    if (!texOk_) return;
    Guard g(lock_);
    if (ready_ >= 0) {
        shown_ = ready_;
        ready_ = -1;
    }
    if (shown_ >= 0) tex_.data = bufs_[shown_];
}

// ------------------------------------------------------------- the threads

void QrCamera::cameraMain(void* p) { ((QrCamera*)p)->cameraLoop(); }

bool QrCamera::openCamera(u32& bytes)
{
    if (R_FAILED(camInit())) {
        state_ = State::NoCamera;
        return false;
    }
    camOpen_ = true;
    bool ok = R_SUCCEEDED(CAMU_SetSize(SELECT_OUT1, SIZE_CTR_TOP_LCD, CONTEXT_A)) &&
              R_SUCCEEDED(CAMU_SetOutputFormat(SELECT_OUT1, OUTPUT_RGB_565, CONTEXT_A)) &&
              R_SUCCEEDED(CAMU_SetFrameRate(SELECT_OUT1, FRAME_RATE_15)) &&
              R_SUCCEEDED(CAMU_SetNoiseFilter(SELECT_OUT1, true)) &&
              R_SUCCEEDED(CAMU_SetAutoExposure(SELECT_OUT1, true)) &&
              R_SUCCEEDED(CAMU_SetAutoWhiteBalance(SELECT_OUT1, true)) &&
              R_SUCCEEDED(CAMU_SetTrimming(PORT_CAM1, false)) &&
              R_SUCCEEDED(CAMU_GetMaxBytes(&bytes, kW, kH)) &&
              R_SUCCEEDED(CAMU_SetTransferBytes(PORT_CAM1, bytes, kW, kH)) &&
              R_SUCCEEDED(CAMU_Activate(SELECT_OUT1)) &&
              R_SUCCEEDED(CAMU_ClearBuffer(PORT_CAM1)) &&
              R_SUCCEEDED(CAMU_StartCapture(PORT_CAM1));
    if (!ok) state_ = State::Failed;
    return ok;
}

void QrCamera::closeCamera()
{
    if (!camOpen_) return;
    CAMU_StopCapture(PORT_CAM1);
    CAMU_Activate(SELECT_NONE);
    camExit();
    camOpen_ = false;
}

void QrCamera::fakeFrame(int n)
{
    // A code held a little unsteadily under a desk lamp.
    qrimg::Scene s;
    s.module = std::max(2.0f, std::min(4.0f, 180.0f / (fakeSize_ + 8)));   // inside the guide
    s.cx = 200 + (float)((n * 7) % 5) - 2;
    s.cy = 120 + (float)((n * 3) % 3) - 1;
    s.angle = 0.06f;
    s.tilt = 0.05f;
    s.dark = 30;
    s.light = 215;
    s.background = 70;
    s.shade = 0.25f;
    s.noise = 10;
    s.seed = (unsigned)n + 1;
    qrimg::renderScene(fakeModules_, fakeSize_, s, raw_, kW, kH);
}

void QrCamera::cameraLoop()
{
    if (fakeSize_ > 0) {   // debug builds only (see setFake)
        state_ = State::Running;
        for (int n = 0; !quit_; n++) {
            fakeFrame(n);
            frameReady();
            svcSleepThread(kFakeFrameNs);
        }
        return;
    }
    u32 bytes = 0;
    if (!openCamera(bytes)) {
        closeCamera();
        return;
    }
    Handle events[2] = {0, 0};   // buffer error, frame received
    CAMU_GetBufferErrorInterruptEvent(&events[0], PORT_CAM1);
    int timeouts = 0;
    while (!quit_) {
        if (!events[1] && R_FAILED(CAMU_SetReceiving(&events[1], raw_, PORT_CAM1, kRawBytes, (s16)bytes))) {
            state_ = State::Failed;
            break;
        }
        s32 index = -1;
        const Result r = svcWaitSynchronizationN(&index, events, events[0] ? 2 : 1, false, kWaitNs);
        if (quit_) break;
        if (R_DESCRIPTION(r) == RD_TIMEOUT || R_FAILED(r)) {
            if (++timeouts > kNoFrameTimeouts) { state_ = State::Failed; break; }
            continue;
        }
        if (events[0] && index == 0) {   // overrun: start the transfer again
            svcCloseHandle(events[1]);
            events[1] = 0;
            CAMU_ClearBuffer(PORT_CAM1);
            CAMU_StartCapture(PORT_CAM1);
            continue;
        }
        svcCloseHandle(events[1]);
        events[1] = 0;
        timeouts = 0;
        svcInvalidateProcessDataCache(CUR_PROCESS_HANDLE, (u32)raw_, kRawBytes);
        if (state_ == State::Starting) state_ = State::Running;
        frameReady();
    }
    for (Handle& h : events)
        if (h) { svcCloseHandle(h); h = 0; }
    closeCamera();
}

void QrCamera::frameReady()
{
    // Preview: into a buffer that is neither on screen nor waiting to be.
    int target = 0;
    {
        Guard g(lock_);
        while (target == shown_ || target == ready_) target++;
    }
    uint16_t* dst = bufs_[target];
    const Swizzle& sw = swizzle();
    for (int y = 0; y < kH; y++) {
        const uint16_t* src = raw_ + (size_t)y * kW;
        uint16_t* base = dst + sw.row[y];
        for (int x = 0; x < kW; x++) base[sw.col[x]] = src[x];
    }
    GSPGPU_FlushDataCache(dst, kTexBytes);
    {
        Guard g(lock_);
        ready_ = target;
    }
    // Decoding: only when the decoder is free (frames meanwhile are dropped).
    if (!paused_ && !decoding_) {
        qrimg::toGray(raw_, kW, {0, 0, kW, kH}, 1, decoder_.image());
        decoding_ = true;
        LightEvent_Signal(&wake_);
    }
}

void QrCamera::decoderMain(void* p)
{
    QrCamera* self = (QrCamera*)p;
    while (!self->quit_) {
        LightEvent_WaitTimeout(&self->wake_, kWaitNs);
        if (self->quit_) break;
        if (!self->decoding_) continue;
        const u64 t0 = svcGetSystemTick();
        // Every other frame evens out the lighting first; the others use
        // quirc's global threshold (each reads codes the other misses).
        if (self->frameNo_++ & 1) qrimg::evenLight(self->decoder_.image(), kW, kH, self->scratch_.data());
        qrimg::Result r;
        const bool found = self->decoder_.decode(r);
        qrimg::Decoder::scrubStack();
        self->decodeUs_ += (uint32_t)((double)(svcGetSystemTick() - t0) / CPU_TICKS_PER_USEC);
        self->decodes_++;
        if (found) {
            Guard g(self->lock_);
            qrimg::wipe(self->result_.payload);
            self->result_.payload.swap(r.payload);
            self->result_.eci = r.eci;
            self->result_.version = r.version;
            self->haveResult_ = true;
            self->paused_ = true;
        }
        qrimg::wipe(r.payload);
        self->decoding_ = false;
    }
    // A frame handed over but never read.
    if (uint8_t* img = self->decoder_.image()) qrimg::wipeBytes(img, (size_t)kW * kH);
}
