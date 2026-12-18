#pragma once
// Beam: send one note, contact, event, to-do or list to someone nearby, or
// receive one: another 3DS over local wireless (with a 6-digit code) or
// infrared, or a Palm by infrared (experimental). See source/beam/.
//
//  - BeamScene: the hub (the launcher tile): Receive, or Send... (pick a kind,
//    then an item).
//  - beamui::sendSheet: the "Beam..." sheet the apps' item menus open.
//  - BeamSessionScene: one session, sending or receiving. Receiving is off
//    until the user picks a way to receive, stops when the screen closes (and
//    on HOME, sleep and exit), and every incoming item is shown first:
//    Accept adds it as a new item, Decline drops it.
// Nothing private is ever offered: no Journal, Expenses, passwords or voice
// memos (beam::Item has no room for them).

#include <string>

#include "beam/Item.hpp"
#include "beam/Session.hpp"
#include "core/Scene.hpp"
#include "ui/ListView.hpp"
#include "ui/Widgets.hpp"

class App;

namespace beamui {
void sendSheet(App& app, const beam::Item& item);
void receiveSheet(App& app);
// Adds an accepted item to its store as a new item; returns the app's name.
const char* store(const beam::Item& item);   // the app it went to; nullptr if it couldn't be saved
// Debug builds: "beam/..." scenes with pretend peers for screenshots.
void debugOpen(App& app);
} // namespace beamui

class BeamScene : public Scene {
public:
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Beam"; }

private:
    void pickKind(App& app);
    BackButton back_;
    int held_ = -1;
};

// Choose the item to send.
class BeamPickScene : public Scene {
public:
    explicit BeamPickScene(beam::Kind kind);
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Beam"; }

private:
    beam::Item itemAt(int row) const;
    beam::Kind kind_;
    std::vector<int> rows_;   // indices into the kind's store
    ListView list_;
    BackButton back_;
};

class BeamSessionScene : public Scene {
public:
    enum class Demo { None, Code, Waiting, Accept, Sending };
    // Sending `item`, or receiving (item ignored).
    BeamSessionScene(bool sending, beam::Transport t, const beam::Item& item = beam::Item(), Demo demo = Demo::None);
    ~BeamSessionScene() override;

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Beam"; }

private:
    void begin();
    void decide(App& app, bool accept);
    void drawCode(Gfx& g, const std::string& digits, float y, bool typing);
    void drawPreview(Gfx& g);
    void drawHow(Gfx& g, float y);
    std::string statusLine(const beam::Session::Status& s) const;
    bool sendFailed() const;
    bool running() const;

    bool sending_;
    beam::Transport transport_;
    beam::Item item_;
    Demo demo_;
    beam::Session session_;
    std::string code_;            // shown (sending) or typed (receiving), wireless only
    bool typing_ = false;         // the receiver is entering the code
    bool started_ = false, awayStop_ = false;
    beam::Incoming pending_;
    bool hasPending_ = false;
    int added_ = 0;
    float time_ = 0;
    int held_ = -1;
    BackButton back_;
};
