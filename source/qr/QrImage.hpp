#pragma once
// From a camera frame to QR payloads (no 3DS APIs; host-tested in
// tests/qr_test.cpp with the same code the console runs):
//
//   camera frame (RGB565, 400x240)
//     -> toGray: the part to read, as 8-bit luma, optionally halved (2x2 mean)
//     -> evenLight: each pixel against its neighbourhood's mean, so shadows
//        and glare don't defeat quirc's single global threshold
//     -> Decoder (quirc): finds and decodes the codes
//
// Everything that held image or payload bytes is wiped (wipeBytes) when a
// decode is done.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

struct quirc;
struct quirc_code;
struct quirc_data;

namespace qrimg {

// Zeroes memory in a way the compiler can't drop (mbedtls_platform_zeroize on
// the console, a volatile loop on the PC).
void wipeBytes(void* p, size_t n);
void wipe(std::string& s);

struct Rect { int x, y, w, h; };

// Luma of crop (inside a frame of rows `stride` pixels apart), each output
// pixel the mean of factor x factor input pixels (factor 1 or 2). Writes
// (crop.w / factor) * (crop.h / factor) bytes to out.
void toGray(const uint16_t* rgb565, int stride, Rect crop, int factor, uint8_t* out);

// Thresholds in place against the local brightness (ZXing's hybrid
// binarizer: 8x8 blocks, each compared with the mean of the 5x5 blocks
// around it): dark pixels become 0, the rest 255. scratch needs
// evenLightScratch(w, h) ints. Blocks write the thresholded pixels after all
// block means are known, so it never reads a pixel it already changed.
size_t evenLightScratch(int w, int h);
void evenLight(uint8_t* img, int w, int h, int* scratch);

struct Result {
    std::string payload;   // raw bytes as decoded
    uint32_t eci = 0;
    int version = 0;
};

class Decoder {
public:
    Decoder() = default;
    ~Decoder();
    Decoder(const Decoder&) = delete;
    Decoder& operator=(const Decoder&) = delete;

    bool init(int w, int h);   // false: out of memory
    int width() const { return w_; }
    int height() const { return h_; }
    uint8_t* image();          // fill this (w * h bytes), then decode()

    // Decodes the image; true with the first code that reads. Mirrored codes
    // are tried too. Wipes the image and quirc's working copies either way.
    bool decode(Result& out);

    // Overwrites the stack below the caller with zeros: quirc_decode leaves
    // the decoded bytes in its stack frame. Call right after decode(), from
    // the same thread.
    static void scrubStack();

private:
    quirc* q_ = nullptr;
    quirc_code* code_ = nullptr;
    quirc_data* data_ = nullptr;
    int w_ = 0, h_ = 0;
};

// ------------------------------------------------------------- test frames
// A synthetic camera frame (RGB565) of a code on paper, for the host tests
// and the debug build's pretend camera.
struct Scene {
    float cx = 200, cy = 120;      // code centre in the frame
    float module = 4;              // pixels per module
    float angle = 0;               // radians
    float tilt = 0;                // perspective: -0.3..0.3 (top edge narrower when > 0)
    int dark = 20, light = 235;    // ink and paper luma
    int background = 90;           // around the paper
    float shade = 0;               // a lighting gradient across the frame: 0..1
    int noise = 0;                 // +- uniform noise on each pixel
    int blur = 0;                  // 3x3 box blur passes
    unsigned seed = 1;
};
void renderScene(const std::vector<uint8_t>& modules, int size, const Scene& s, uint16_t* frame, int w, int h);

} // namespace qrimg
