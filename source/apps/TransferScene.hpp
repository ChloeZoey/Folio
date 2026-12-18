#pragma once
// Transfer: share Folio with a browser on the same Wi-Fi network. While this
// screen is open, Folio serves a small web site (see TransferSite.hpp) at the
// address shown on top, guarded by a 6-digit pairing code that changes each
// time. The browser can read notes, the journal, lists, contacts, events,
// to-dos and expenses, download them (.vcf, .ics, .csv, a full backup) and
// add notes and list items.
//
// The site is served over HTTPS with a certificate the console makes itself
// (see TransferTls.hpp); its fingerprint is shown so it can be compared with
// the one the browser shows.
//
// Sharing is off when the screen opens: the user starts it (A or the button,
// or the launcher's "Start sharing" quick action). It stops when the screen
// closes, on the HOME menu, on sleep and when Folio exits. A: start / stop.
// X: a new key and certificate. B: back. While sharing, the top screen also
// shows a QR code of the address with the code in it ("Scan to connect").

#include "apps/TransferServer.hpp"
#include "apps/TransferTls.hpp"
#include "apps/TransferSite.hpp"
#include "core/Scene.hpp"
#include "core/SecureMem.hpp"
#include "qr/QrShare.hpp"
#include "ui/Widgets.hpp"

class TransferScene : public Scene {
public:
    TransferScene();
    ~TransferScene() override;

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    void drawOffscreen(Gfx& g) override;   // the pairing QR code
    const char* title() const override { return "Transfer"; }

    // Starts sharing now (the "Start sharing" quick action).
    void startSharing() { start(); }

private:
    void start();
    void stop();
    bool sharing() const;

    void prepareIdentity(App& app);
    void writeBench();

    transfer::Identity identity_;   // before server_: it serves with it
    transfer::Server server_;
    TransferSite site_;
    BackButton back_;
    bool held_ = false;
    // "Scan to connect": https://<ip>[:port]/pair?code=<code> as a QR code,
    // remade when the address or code changes. The code is a secret for the
    // session: the text is kept only to notice a change, and both are wiped.
    qrshare::CodeImage pairCode_;
    SecureString pairUrl_;
    bool awayStop_ = false;   // stopped by HOME or sleep
    bool everStarted_ = false;   // shared at least once since the screen opened
    bool demo_ = false;       // debug screenshots: pretend a browser is connected
    float time_ = 0;
    std::string bench_;       // debug builds, "/tlsbench": handshake math timings
    std::string benchLog_;
    u64 benchWritten_ = 0;
    float maxDt_ = 0;
    u64 lastFrameMs_ = 0;         // the longest frame since the last bench write
};
