#include "apps/TransferScene.hpp"

#include <3ds.h>
#include <cmath>
#include <cstdio>
#include <string>

#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/DebugOpen.hpp"
#include "core/Sound.hpp"
#include "ui/Gfx.hpp"
#include "ui/Icons.hpp"
#include "ui/Segment.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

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
    start();
}

TransferScene::~TransferScene() { stop(); }

void TransferScene::start()
{
    site_.reset();
    if (debugFlag("/testcode")) site_.setCode("123456");   // debug builds: a known code for scripted tests
    awayStop_ = false;
    if (!demo_) server_.start();
}

void TransferScene::stop() { server_.stop(); }

bool TransferScene::sharing() const { return demo_ || server_.state() != transfer::Server::State::Off; }

void TransferScene::update(App& app, const Input& in, float dt)
{
    time_ += dt;
    if (server_.takeStoppedByApt()) awayStop_ = true;

    const std::string ip = server_.ip();
    const int port = server_.port();
    server_.poll([&](const web::Request& req, const std::string& peer, transfer::Response& res) {
        site_.handle(req, peer, res, ip, port);
    });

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
            body = awayStop_ ? "It stopped when the 3DS went to sleep or the HOME Menu. Press  to share again "
                               "(with a new code)."
                             : "Press  to share again. Each time gets a new pairing code.";
            break;
        }
        drawIcon(g, IconId::Transfer, 200, 82, 56, iconColor, kBgTop0);
        g.text(head, 200, 122, 0.62f, kInk, Align::Center);
        g.textWrapped(body, 40, 152, 0.45f, kInkSoft, 320);
        return;
    }

    const std::string url = demo_ ? "http://192.168.1.20/" : server_.url();
    g.text("On a computer or phone on the same Wi-Fi, open", 200, 36, 0.45f, kInkSoft, Align::Center);
    g.textFit(url.c_str(), 200, 54, 352, 0.82f, g_dark ? hex(0xD58BF0) : kAccentTr, Align::Center);
    g.setDepth(depth::kContent);

    g.text("and type this code:", 200, 88, 0.45f, kInkSoft, Align::Center);
    const std::string code = demo_ ? std::string("482913") : site_.code();
    SegmentStyle seg;
    seg.digitW = 26; seg.digitH = 46; seg.thickness = 6; seg.spacing = 8;
    seg.on = kInk; seg.off = kInkGhost;
    g.setDepth(depth::kHero);
    // Two groups of three, so it reads like "482 913".
    const std::string a = code.substr(0, 3), b = code.substr(3);
    const float gw = segmentWidth(a.c_str(), seg), gap = 24;
    segmentDraw(g, a.c_str(), 200 - gw - gap * 0.5f, 108, seg);
    segmentDraw(g, b.c_str(), 200 + gap * 0.5f, 108, seg);
    g.setDepth(depth::kContent);

    // Who's connected, and what happened lately.
    g.rect(30, 164, 340, 1, inkA(0x20));
    const std::string peer = demo_ ? std::string("192.168.1.31") : site_.activePeer(now);
    if (!peer.empty()) {
        g.circle(36, 178, 4, kGood);
        const std::string s = "Connected: " + peer + (server_.busy() ? "  \u00B7  sending\u2026" : "");
        g.textFit(s.c_str(), 46, 169, 320, 0.5f, kInk);
    } else {
        const int wait = site_.throttleSeconds(now);
        std::string s = wait > 0 ? "Too many wrong codes: wait " + std::to_string(wait) + " s"
                                 : site_.sessions() ? "Browser idle" : "Waiting for a browser…";
        g.circle(36, 178, 4, wait > 0 ? kDanger : fade(kInkSoft, 0.6f + 0.4f * (float)(0.5 + 0.5 * std::sin(time_ * 3))));
        g.text(s.c_str(), 46, 169, 0.5f, wait > 0 ? kDanger : kInkSoft);
    }
    std::vector<TransferSite::LogLine> log = site_.log();
    if (demo_ && log.empty()) {
        log.push_back({"Connected: 192.168.1.31", now - 95000});
        log.push_back({"New note: Packing for Lisbon", now - 40000});
        log.push_back({"Added 3 items to Groceries", now - 2000});
    }
    float y = 190;
    for (int i = (int)log.size() - 1, shownLines = 0; i >= 0 && shownLines < 2; i--, shownLines++) {
        const std::string when = ago(log[i].ms, now);
        const float ww = g.textWidth(when.c_str(), 0.42f);
        g.textFit(log[i].text.c_str(), 46, y, 324 - ww - 12, 0.42f, kInk);
        g.text(when.c_str(), 370, y, 0.42f, kInkSoft, Align::Right);
        y += 18;
    }
}

void TransferScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    g.text("Wi-Fi transfer", 160, 10, 0.55f, kInk, Align::Center);

    const bool on = sharing();
    g.textWrapped(on ? "While this screen is open, a browser that has the code can read your notes, journal, lists, "
                       "contacts, calendar, to-dos and expenses, download them, and add notes and list items."
                     : "Share again to let a browser on your network read and download your Folio data.",
                  18, 44, 0.42f, kInkSoft, 284);
    drawButton(g, kBtnX, kBtnY, kBtnW, kBtnH, on ? "Stop sharing" : "Share again", held_, on ? kDanger : kAccentTr);
    g.text(on ? "Leaving this screen also stops sharing." : "", 160, 196, 0.4f, kInkSoft, Align::Center);
    drawHints(g, on ? " Stop    Back" : " Share    Back");
}
