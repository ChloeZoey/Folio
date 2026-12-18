#pragma once
// Scanning a QR code with the outer camera: the live preview on the top
// screen with a framing guide and a hint, and the camera's state. The QR
// Scanner app draws the same screens (qrscan::drawTop/drawStatus);
// QrScanScene is the scanner on its own, for apps that want one code back
// (2FA Codes' "Scan QR code").

#include <functional>
#include <string>

#include <3ds/types.h>

#include "core/Scene.hpp"
#include "qr/QrCamera.hpp"
#include "ui/Widgets.hpp"

namespace qrscan {
// The preview (or what the camera is doing instead), the guide and the hint.
void drawTop(Gfx& g, const QrCamera& cam, u32 accent, float time);
// One line about the camera's state for the bottom screen ("" while it runs).
const char* statusText(const QrCamera& cam);
// Debug builds: the decode time and count, for measurements.
void drawTiming(Gfx& g, const QrCamera& cam, float x, float y);
// Debug builds: make the camera show this text as a code ("qr/demo/...").
void fakeFrom(QrCamera& cam, const std::string& text);
} // namespace qrscan

class QrScanScene : public Scene {
public:
    // onCode gets the code's text, already cleaned (qr::sanitize); it is
    // wiped after the call. The scanner has closed itself by then. guard runs
    // every frame (2FA Codes: its lock); false closes the scanner with nothing.
    using Callback = std::function<void(App& app, std::string& text)>;
    QrScanScene(std::string heading, u32 accent, Callback onCode, std::function<bool(const Input&)> guard = nullptr);
    ~QrScanScene() override;

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    void drawOffscreen(Gfx& g) override;
    const char* title() const override { return "Scan"; }
    bool showsStatusBar() const override { return false; }

    QrCamera& camera() { return cam_; }

private:
    std::string heading_;
    u32 accent_;
    Callback onCode_;
    std::function<bool(const Input&)> guard_;
    QrCamera cam_;
    float time_ = 0;
    BackButton back_;
};
