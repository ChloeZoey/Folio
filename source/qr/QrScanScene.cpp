#include "qr/QrScanScene.hpp"

#include <cmath>
#include <cstdio>

#include "core/App.hpp"
#include "core/DebugOpen.hpp"
#include "core/Input.hpp"
#include "core/Sound.hpp"
#include "qr/QrContent.hpp"
#include "qr/QrFormats.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"

using namespace theme;

namespace qrscan {

namespace {
constexpr float kGuide = 200;   // the framing square on the 400x240 preview
}

void drawTop(Gfx& g, const QrCamera& cam, u32 accent, float time)
{
    g.setDepth(0);
    const u32 shade = hex(0x000000, 0x80);
    if (cam.hasFrame()) {
        g.image(cam.image(), 0, 0);
    } else {
        g.rect(0, 0, 400, 240, hex(0x101820));
        const char* s = statusText(cam);
        if (!*s) s = "Starting the camera…";
        g.text(s, 200, 112, 0.5f, hex(0xDDE6EE), Align::Center);
    }
    // Darken around the guide; corner marks on it.
    const float x0 = 200 - kGuide / 2, y0 = 12, x1 = x0 + kGuide, y1 = y0 + kGuide;
    g.rect(0, 0, 400, y0, shade);
    g.rect(0, y1, 400, 240 - y1, shade);
    g.rect(0, y0, x0, kGuide, shade);
    g.rect(x1, y0, 400 - x1, kGuide, shade);
    const float a = 0.75f + 0.25f * std::sin(time * 3.0f);
    const u32 c = lerp(kWhite, accent, a * 0.5f);
    const float L = 28, T = 4;
    for (int i = 0; i < 4; i++) {
        const float cx = (i & 1) ? x1 : x0, cy = (i & 2) ? y1 : y0;
        const float sx = (i & 1) ? -1.f : 1.f, sy = (i & 2) ? -1.f : 1.f;
        g.rect(sx > 0 ? cx - T / 2 : cx - L + T / 2, cy - T / 2, L, T, c);
        g.rect(cx - T / 2, sy > 0 ? cy - T / 2 : cy - L + T / 2, T, L, c);
    }
    g.text("Hold the code 10–20 cm away in good light", 200, 218, 0.45f, kWhite, Align::Center);
}

const char* statusText(const QrCamera& cam)
{
    switch (cam.state()) {
    case QrCamera::State::Running: return "";
    case QrCamera::State::Starting:
    case QrCamera::State::Off: return "Starting the camera…";
    case QrCamera::State::NoCamera: return "The camera isn't available (is another app using it?)";
    case QrCamera::State::Failed: return "The camera stopped working. Go back and try again.";
    }
    return "";
}

void drawTiming(Gfx& g, const QrCamera& cam, float x, float y)
{
    if (!debugFlag("/timing")) return;
    char buf[96];
    snprintf(buf, sizeof buf, "decode %.1f ms mean, %d frames%s", cam.decodeMs(), cam.decodes(),
             cam.onExtraCore() ? " (core 2)" : "");
    g.text(buf, x, y, 0.4f, kInkSoft);
}

void fakeFrom(QrCamera& cam, const std::string& text)
{
    qrfmt::Fit fit;
    if (!qrfmt::encodeForScreen(text, fit, 40)) return;
    cam.setFake(fit.modules, fit.size);
    fit.wipe();
}

} // namespace qrscan

QrScanScene::QrScanScene(std::string heading, u32 accent, Callback onCode, std::function<bool(const Input&)> guard)
    : heading_(std::move(heading)), accent_(accent), onCode_(std::move(onCode)), guard_(std::move(guard))
{
#ifdef FOLIO_AUTOOPEN
    if (debugFlag("/fake"))   // a made-up camera (Azahar's camera settings are left alone)
        qrscan::fakeFrom(cam_, "otpauth://totp/Example%20Mail:alex%40example.com?secret=JBSWY3DPEHPK3PXP&issuer=Example%20Mail");
#endif
}

QrScanScene::~QrScanScene() { cam_.stop(); }

void QrScanScene::drawOffscreen(Gfx&) { cam_.updateTexture(); }

void QrScanScene::update(App& app, const Input& in, float dt)
{
    time_ += dt;
    if (guard_ && !guard_(in)) {
        cam_.stop();
        app.pop();
        return;
    }
    // First frame, and back from the HOME Menu or sleep.
    if (cam_.state() == QrCamera::State::Off || cam_.away()) cam_.start();

    qrimg::Result r;
    if (cam_.takeResult(r)) {
        cam_.stop();   // the frames are wiped here too
        std::string text = qr::sanitize(r.payload, r.eci);
        qrimg::wipe(r.payload);
        sound::play(Sfx::Success);
        Callback cb = onCode_;
        app.pop();
        if (cb) cb(app, text);
        qrimg::wipe(text);
        return;
    }
    if (back_.update(in) || in.pressed(KEY_B)) {
        cam_.stop();
        sound::play(Sfx::Close);
        app.pop();
    }
}

void QrScanScene::drawTop(Gfx& g) { qrscan::drawTop(g, cam_, accent_, time_); }

void QrScanScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    g.text(heading_.c_str(), kBackRight + 4, 10, 0.55f, kInk);
    drawPanel(g, 8, 44, 304, 150);
    const char* st = qrscan::statusText(cam_);
    if (*st) {
        g.textWrapped(st, 20, 56, 0.48f, cam_.state() == QrCamera::State::Running ? kInk : kDanger, 280);
    } else {
        g.textWrapped("Point the outer camera at the QR code and keep it inside the corners on the top screen. "
                      "It reads by itself.", 20, 56, 0.46f, kInk, 280);
        g.textWrapped("Too dark or blurry? Move into brighter light, hold steady, or move back a little.", 20, 126,
                      0.42f, kInkSoft, 280);
    }
    qrscan::drawTiming(g, cam_, 14, 198);
    drawHints(g, " Back");
}
