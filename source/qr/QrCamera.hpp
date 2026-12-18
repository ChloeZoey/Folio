#pragma once
// The outer camera, read for QR codes (the scanner part shared by the QR
// Scanner app and 2FA Codes' "Scan QR code").
//
// Two threads while it runs:
//   camera   receives 400x240 RGB565 frames from cam:u (15 fps), turns each
//            into the preview texture (three buffers: the one on screen, the
//            newest finished one, the one being written), and when the
//            decoder is idle hands it the frame as grey; frames that arrive
//            while it is busy are only previewed
//   decoder  quirc on the whole frame, alternating ZXing-style local
//            thresholding and quirc's own global one; at a lower priority
//            than the UI so the preview stays smooth
//
// A decoded code is held until the scene takes it; decoding then pauses.
// The camera stops (threads joined, camera deactivated, cam:u closed) on
// stop(), on destruction, and from an APT hook when the console sleeps, goes
// to the HOME Menu or exits; away() then says to start it again on return.
// Camera frames, the grey image and payloads are wiped after use.

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include <3ds.h>
#include <citro2d.h>

#include "qr/QrImage.hpp"

class QrCamera {
public:
    enum class State { Off, Starting, Running, NoCamera, Failed };
    static constexpr int kW = 400, kH = 240;

    QrCamera();
    ~QrCamera();

    void start();
    void stop();
    State state() const { return state_.load(); }
    bool away() const { return away_.load(); }   // stopped by sleep/HOME: start() again when back

    // A decoded code (raw bytes and ECI). Decoding stays paused until
    // resumeDecoding(). The caller wipes `out`.
    bool takeResult(qrimg::Result& out);
    void resumeDecoding();

    // Call from Scene::drawOffscreen (the GPU is done with the last frame):
    // puts the newest preview frame on the texture.
    void updateTexture();
    bool hasFrame() const { return shown_ >= 0; }
    const C2D_Image& image() const { return image_; }

    // Measurements: mean decode time (ms) and how many frames were decoded.
    float decodeMs() const;
    int decodes() const { return decodes_.load(); }
    bool onExtraCore() const { return extraCore_; }

    // Debug builds: no camera; frames of this code (modules, size) are made
    // up instead, with noise, so screenshots and timings can run in Azahar
    // without touching its camera settings.
    void setFake(const std::vector<uint8_t>& modules, int size);

private:
    static void cameraMain(void* self);
    static void decoderMain(void* self);
    static void aptHook(APT_HookType hook, void* self);
    void cameraLoop();
    bool openCamera(u32& transferBytes);
    void closeCamera();
    void fakeFrame(int n);
    void frameReady();   // raw_ holds a new frame
    void wipeBuffers();

    std::atomic<State> state_{State::Off};
    std::atomic<bool> away_{false};
    std::atomic<bool> quit_{false};
    std::atomic<bool> decoding_{false};    // the decoder has a frame
    std::atomic<bool> paused_{false};      // a result is waiting
    std::atomic<int> decodes_{0};
    std::atomic<uint32_t> decodeUs_{0};     // total decode time, microseconds (reset at start)
    LightLock lock_;
    LightEvent wake_;                      // the decoder has work
    Thread camThread_ = nullptr, decThread_ = nullptr;
    aptHookCookie hook_;
    bool hooked_ = false;
    bool camOpen_ = false;
    bool extraCore_ = false;

    uint16_t* raw_ = nullptr;              // the frame being received (linear memory)
    uint16_t* bufs_[3] = {nullptr, nullptr, nullptr};   // tiled 512x256 RGB565 preview frames
    int shown_ = -1, ready_ = -1;          // under lock_
    C3D_Tex tex_;
    Tex3DS_SubTexture sub_;
    C2D_Image image_;
    bool texOk_ = false;
    void* texOwnData_ = nullptr;           // the buffer C3D_TexInit made (put back before deleting)

    qrimg::Decoder decoder_;
    std::vector<int> scratch_;
    int frameNo_ = 0;
    qrimg::Result result_;
    bool haveResult_ = false;              // under lock_

    std::vector<uint8_t> fakeModules_;
    int fakeSize_ = 0;
};
