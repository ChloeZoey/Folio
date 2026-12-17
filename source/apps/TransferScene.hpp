#pragma once
// Transfer: share Folio with a browser on the same Wi-Fi network. While this
// screen is open, Folio serves a small web site (see TransferSite.hpp) at the
// address shown on top, guarded by a 6-digit pairing code that changes each
// time. The browser can read notes, the journal, lists, contacts, events,
// to-dos and expenses, download them (.vcf, .ics, .csv, a full backup) and
// add notes and list items.
//
// Sharing starts when the screen opens and stops when it closes, on the HOME
// menu, on sleep and when Folio exits. A: stop / share again. B: back.

#include "apps/TransferServer.hpp"
#include "apps/TransferSite.hpp"
#include "core/Scene.hpp"
#include "ui/Widgets.hpp"

class TransferScene : public Scene {
public:
    TransferScene();
    ~TransferScene() override;

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Transfer"; }

private:
    void start();
    void stop();
    bool sharing() const;

    transfer::Server server_;
    TransferSite site_;
    BackButton back_;
    bool held_ = false;
    bool awayStop_ = false;   // stopped by HOME or sleep
    bool demo_ = false;       // debug screenshots: pretend a browser is connected
    float time_ = 0;
};
