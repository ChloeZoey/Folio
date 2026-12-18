#include "apps/TransferScene.hpp"

#include <3ds.h>
#include <cmath>
#include <cstdio>
#include <string>

#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/DebugOpen.hpp"
#include "core/Sound.hpp"
#include "core/Storage.hpp"
#include "scenes/DialogScene.hpp"
#include "ui/Gfx.hpp"
#include "ui/Icons.hpp"
#include "ui/Segment.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"
#include <algorithm>

using namespace theme;

namespace {
const u32 kAccentTr = hex(0x9A43C9);
constexpr float kBtnX = 60, kBtnY = 128, kBtnW = 200, kBtnH = 56;

std::string ago(u64 ms, u64 now)
{
    const u64 s = now > ms ? (now - ms) / 1000 : 0;
    if (s < 5) return "just now";
    if (s < 60) return std::to_string(s) + " s ago";
    return std::to_string(s / 60) + " min ago";
}
} // namespace

TransferScene::TransferScene()
{
    demo_ = debugFlag("/connected");
    server_.setIdentity(&identity_);
    if (debugFlag("/tlsbench")) bench_ = transfer::benchmark();
    // Off until the user starts it. Debug builds can start it straight away
    // for scripted tests ("/start", or the flags that need a running server).
    if (debugFlag("/start") || debugFlag("/testcode") || debugFlag("/tlsbench")) start();
}

TransferScene::~TransferScene() { stop(); }

void TransferScene::drawOffscreen(Gfx&)
{
    // Here the GPU is done with the last frame, so the texture can change.
    const bool on = demo_ || server_.state() == transfer::Server::State::Listening;
    SecureString url;
    if (on) url = demo_ ? web::pairUrl("192.168.1.20", 443, "482913") : web::pairUrl(server_.ip(), server_.port(), site_.code());
    if (url == pairUrl_) return;
    pairUrl_ = url;
    if (on) pairCode_.set(url, 10);
    else pairCode_.clear();
}

void TransferScene::start()
{
    site_.reset();
    if (debugFlag("/testcode")) site_.setCode("123456");   // debug builds: a known code for scripted tests
    awayStop_ = false;
    everStarted_ = true;
    if (!demo_) server_.start();
}

void TransferScene::stop() { server_.stop(); }

void TransferScene::prepareIdentity(App& app)
{
    // Loading the saved certificate is quick; the first time, a key and a
    // signed certificate take a moment.
    const std::string ip = server_.pendingIp();
    bool ok = false;
    app.runBusy("Preparing encryption\u2026", [&](const Progress&) { ok = identity_.prepare(ip); });
    server_.identityReady(ok, identity_.error());
}

// Debug builds ("/tlsbench"): the math timings and the handshakes so far, in
// the data folder for scripted tests to read.
void TransferScene::writeBench()
{
    const u64 now = osGetTime();
    if (bench_.empty() || now - benchWritten_ < 2000) return;
    benchWritten_ = now;
    const transfer::Server::Stats s = server_.stats();
    char line[400];
    snprintf(line, sizeof line,
             "handshakes: full %d (last %d ms, max %d ms), resumed %d (last %d ms), failed %d\n"
             "identity: last make %d ms\nfingerprint: %s\nport %d, http %d\nlast error -0x%04x in phase %d\n"
             "longest frame gap: %d ms\n",
             s.full, s.lastFullMs, s.maxFullMs, s.resumed, s.lastResumedMs, s.failed, (int)identity_.lastMakeMs(),
             identity_.fingerprint().c_str(), server_.port(), server_.httpPort(), -s.lastError,
             s.lastErrorPhase, (int)(maxDt_ * 1000));
    maxDt_ = 0;
    benchLog_ += line;
    storage::writeTextAtomic(storage::path("tls-bench.txt"), bench_ + benchLog_);
}

bool TransferScene::sharing() const { return demo_ || server_.state() != transfer::Server::State::Off; }

void TransferScene::update(App& app, const Input& in, float dt)
{
    time_ += dt;
    if (!bench_.empty()) {   // debug measuring: the longest gap between frames (dt is capped)
        const u64 t = osGetTime();
        if (lastFrameMs_ && (float)(t - lastFrameMs_) / 1000.0f > maxDt_) maxDt_ = (float)(t - lastFrameMs_) / 1000.0f;
        lastFrameMs_ = t;
    }
    if (server_.takeStoppedByApt()) awayStop_ = true;

    const std::string ip = server_.ip();
    const int port = server_.port();
    server_.poll([&](const web::Request& req, const std::string& peer, transfer::Response& res) {
        site_.handle(req, peer, res, ip, port);
    }, [&](const web::Request& head) { return site_.admitUpload(head, ip, port); });
    if (server_.state() == transfer::Server::State::NeedsIdentity) prepareIdentity(app);
    writeBench();

    const bool backTap = back_.update(in);
    held_ = in.holdingIn(kBtnX, kBtnY, kBtnW, kBtnH);
    if (in.pressed(KEY_A) || in.tappedIn(kBtnX, kBtnY, kBtnW, kBtnH)) {
        if (sharing()) {
            demo_ = false;
            stop();
            sound::play(Sfx::Close);
        } else {
            start();
            sound::play(Sfx::Open);
        }
    } else if (in.pressed(KEY_X)) {
        sound::play(Sfx::Open);
        app.push(std::make_unique<DialogScene>(
            "New certificate?",
            "This 3DS makes a new key and certificate. Browsers will warn once more, and the fingerprint changes.",
            "Make new", "Cancel",
            [this](App&, bool ok) {
                if (!ok) return;
                const bool was = sharing();
                stop();
                identity_.renew();
                if (was) start();
            },
            true));
    } else if (in.pressed(KEY_B) || backTap) {
        sound::play(Sfx::Close);
        app.pop();   // the destructor stops sharing
    }
}

void TransferScene::drawTop(Gfx& g)
{
    using State = transfer::Server::State;
    const State st = demo_ ? State::Listening : server_.state();
    const u64 now = rtc::nowMs();

    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 28, 372, 204);
    g.setDepth(depth::kContent);

    if (st != State::Listening) {
        const char* head = "";
        const char* body = "";
        u32 iconColor = lerp(kInkSoft, kBgTop0, 0.35f);
        switch (st) {
        case State::NeedsIdentity:
            head = "Preparing encryption\u2026";
            body = "";
            break;
        case State::NoNetwork:
            head = "Not connected to Wi-Fi";
            body = "Turn wireless on and connect to your network (System Settings > Internet Settings). "
                   "Sharing starts by itself as soon as this 3DS is online.";
            break;
        case State::Failed:
            head = "Couldn't start sharing";
            body = server_.error();
            iconColor = kDanger;
            break;
        default:
            head = "Sharing is off";
            if (awayStop_)
                body = "It stopped when the 3DS went to sleep or the HOME Menu. Press \uE000 to share again "
                       "(with a new code).";
            else if (!everStarted_)
                body = "Nothing is shared until you start it. Press \uE000 or Start sharing below; it stops "
                       "again when you leave this screen.";
            else
                body = "Press \uE000 to share again. Each time gets a new pairing code.";
            break;
        }
        drawIcon(g, IconId::Transfer, 200, 82, 56, iconColor, kBgTop0);
        g.text(head, 200, 122, 0.62f, kInk, Align::Center);
        g.textWrapped(body, 40, 152, 0.45f, kInkSoft, 320);
        return;
    }

    const std::string url = demo_ ? "https://192.168.1.20/" : server_.url();
    const std::string code = demo_ ? std::string("482913") : site_.code();
    const u32 urlColor = g_dark ? hex(0xD58BF0) : kAccentTr;
    const std::string fp = demo_ ? std::string("3F A0 92 5C  D1 07 E4 B8") : identity_.fingerprint();
    const bool qr = pairCode_.ready();

    // With the QR code ("Scan to connect") on the left, the address, the
    // certificate and the typed code on the right.
    float x0 = 30, w = 340, cx = 200;
    if (qr) {
        const int px = std::min(5, 176 / pairCode_.modules());
        const int side = pairCode_.modules() * px;
        const float qy = std::floor(28 + (204 - side) * 0.5f);
        g.setDepth(depth::kContent);
        g.rect(22, qy, (float)side, (float)side, hex(0xFFFFFF));
        pairCode_.draw(g, 22, qy, px);
        x0 = 22 + side + 12;
        w = 378 - x0;
        cx = x0 + w * 0.5f;
        g.text("Scan with a phone's camera,", cx, 34, 0.42f, kInkSoft, Align::Center);
        g.text("or on the same Wi-Fi open", cx, 50, 0.42f, kInkSoft, Align::Center);
        g.textFit(url.c_str(), cx, 66, w, 0.58f, urlColor, Align::Center);
        const float lw = g.textWidth("Certificate", 0.4f) + 16;
        drawIcon(g, IconId::Lock, cx - lw * 0.5f + 6, 97, 12, kGood, kBgTop0);
        g.text("Certificate", cx - lw * 0.5f + 16, 90, 0.4f, kInkSoft);
        g.textFit(fp.c_str(), cx, 105, w, 0.4f, kInkSoft, Align::Center);
        g.text("and type this code:", cx, 122, 0.42f, kInkSoft, Align::Center);
        SegmentStyle seg;
        seg.digitW = 16; seg.digitH = 30; seg.thickness = 4; seg.spacing = 5;
        seg.on = kInk; seg.off = kInkGhost;
        g.setDepth(depth::kHero);
        const std::string a = code.substr(0, 3), b = code.substr(3);
        const float gw = segmentWidth(a.c_str(), seg), gap = 14;
        segmentDraw(g, a.c_str(), cx - gw - gap * 0.5f, 140, seg);
        segmentDraw(g, b.c_str(), cx + gap * 0.5f, 140, seg);
        g.setDepth(depth::kContent);
    } else {
        g.text("On a computer or phone on the same Wi-Fi, open", 200, 34, 0.45f, kInkSoft, Align::Center);
        g.textFit(url.c_str(), 200, 50, 352, 0.8f, urlColor, Align::Center);
        g.setDepth(depth::kContent);
        // The lock, and the start of the certificate's fingerprint to compare
        // with the browser's.
        {
            const std::string s = "Encrypted \u00B7 certificate " + fp;
            const float tw = g.textWidth(s.c_str(), 0.42f) + 16;
            const float x = 200 - tw * 0.5f;
            drawIcon(g, IconId::Lock, x + 6, 83, 13, kGood, kBgTop0);
            g.text(s.c_str(), x + 16, 76, 0.42f, kInkSoft);
        }
        g.text("and type this code:", 200, 94, 0.45f, kInkSoft, Align::Center);
        SegmentStyle seg;
        seg.digitW = 26; seg.digitH = 44; seg.thickness = 6; seg.spacing = 8;
        seg.on = kInk; seg.off = kInkGhost;
        g.setDepth(depth::kHero);
        // Two groups of three, so it reads like "482 913".
        const std::string a = code.substr(0, 3), b = code.substr(3);
        const float gw = segmentWidth(a.c_str(), seg), gap = 24;
        segmentDraw(g, a.c_str(), 200 - gw - gap * 0.5f, 114, seg);
        segmentDraw(g, b.c_str(), 200 + gap * 0.5f, 114, seg);
        g.setDepth(depth::kContent);
    }

    // Who's connected, and what happened lately.
    const float sy = qr ? 178 : 166;   // under the code
    g.rect(x0, sy, 370 - x0, 1, inkA(0x20));
    const std::string peer = demo_ ? std::string("192.168.1.31") : site_.activePeer(now);
    if (!peer.empty()) {
        g.circle(x0 + 6, sy + 14, 4, kGood);
        const std::string s = "Connected: " + peer + (server_.busy() ? "  \u00B7  sending\u2026" : "");
        g.textFit(s.c_str(), x0 + 16, sy + 5, 354 - x0, qr ? 0.44f : 0.5f, kInk);
    } else {
        const int wait = site_.throttleSeconds(now);
        std::string s = wait > 0 ? "Too many wrong codes: wait " + std::to_string(wait) + " s"
                                 : site_.sessions() ? "Browser idle" : "Waiting for a browser…";
        g.circle(x0 + 6, sy + 14, 4, wait > 0 ? kDanger : fade(kInkSoft, 0.6f + 0.4f * (float)(0.5 + 0.5 * std::sin(time_ * 3))));
        g.textFit(s.c_str(), x0 + 16, sy + 5, 354 - x0, qr ? 0.44f : 0.5f, wait > 0 ? kDanger : kInkSoft);
    }
    std::vector<TransferSite::LogLine> log = site_.log();
    if (demo_ && log.empty()) {
        log.push_back({"Connected: 192.168.1.31", now - 95000});
        log.push_back({"New note: Packing for Lisbon", now - 40000});
        log.push_back({"Added 3 items to Groceries", now - 2000});
    }
    float y = sy + 26;
    for (int i = (int)log.size() - 1, shownLines = 0; i >= 0 && shownLines < (qr ? 1 : 2); i--, shownLines++) {
        const std::string when = ago(log[i].ms, now);
        const float ww = g.textWidth(when.c_str(), 0.42f);
        g.textFit(log[i].text.c_str(), x0 + 16, y, 354 - x0 - ww - 12, 0.42f, kInk);
        g.text(when.c_str(), 370, y, 0.42f, kInkSoft, Align::Right);
        y += 18;
    }
}

void TransferScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    g.text("Wi-Fi transfer", 160, 10, 0.55f, kInk, Align::Center);

    const bool on = sharing();
    g.textWrapped(on ? "While this screen is open, a browser that has the code can read and download your Folio "
                       "data, and add notes and list items. A phone can scan the QR code on top instead of typing the code. "
                       "The connection is encrypted. Browsers (a phone's too) warn about it the first time, as this "
                       "3DS made its own certificate: if the fingerprint on top matches the browser's, go on."
                     : "Start sharing to let a browser on your network read and download your Folio data, "
                       "after typing the code shown on top.",
                  16, 36, 0.4f, kInkSoft, 288);
    drawButton(g, kBtnX, kBtnY, kBtnW, kBtnH, on ? "Stop sharing" : everStarted_ ? "Share again" : "Start sharing", held_, on ? kDanger : kAccentTr);
    g.text(on ? "Leaving this screen also stops sharing." : "", 160, 192, 0.4f, kInkSoft, Align::Center);
    drawHints(g, on ? "\uE000 Stop   \uE002 New certificate   \uE001 Back"
                    : "\uE000 Share   \uE002 New certificate   \uE001 Back");
}
