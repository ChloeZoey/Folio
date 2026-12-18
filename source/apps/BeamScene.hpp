#pragma once
// Beam: send a note, contact, event, to-do or list (or several together) to
// someone nearby, or receive them: another 3DS over local wireless (with a
// 6-digit code) or infrared, or a Palm by infrared (experimental). See
// source/beam/.
//
//  - BeamScene: the hub (the launcher tile): Receive, or Send... (pick a kind,
//    then an item, or a whole group: "All contacts", "Notes in Personal").
//  - beamui::shareSheet: the "Share..." sheet the apps' item menus open: the
//    three ways to beam, and "Show as QR code" when the item can be one.
//  - BeamSessionScene: one session, sending or receiving. Receiving is off
//    until the user picks a way to receive, stops when the screen closes (and
//    on HOME, sleep and exit), and everything incoming is shown first:
//    Accept adds it as new items, Decline drops it.
// Nothing private is ever offered: no Journal, Expenses, passwords or voice
// memos (beam::Item has no room for them).

#include <string>
#include <vector>

#include "beam/Item.hpp"
#include "beam/Session.hpp"
#include "core/Scene.hpp"
#include "ui/ListView.hpp"
#include "ui/Widgets.hpp"

class App;

namespace beamui {
// "Share…": Nearby 3DS, Infrared (3DS), Infrared (Palm), then "Show as QR
// code" unless the item has no text (a scribble). A scribble's ink is read
// first (a toast if it can't be).
void shareSheet(App& app, const beam::Item& item);
// Beam's own picker: the three ways only.
void sendSheet(App& app, const beam::Item& item);
// Several together (one Accept on the other side). `what` heads the sheet
// and the session ("Notes in Personal") and names a Palm's object.
void sendSheet(App& app, std::vector<beam::Item> items, const std::string& what);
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
    struct Group {
        std::string label;          // "All contacts", "Notes in Personal"
        std::vector<int> members;   // indices into the kind's store
    };
    beam::Item itemAt(int index) const;   // from the kind's store
    std::vector<beam::Item> groupItems(const Group& g) const;
    std::string groupLine(const Group& g) const;
    beam::Kind kind_;
    std::vector<Group> groups_;   // the first rows
    std::vector<int> rows_;       // then single items: indices into the kind's store
    ListView list_;
    BackButton back_;
};

class BeamSessionScene : public Scene {
public:
    enum class Demo { None, Code, Waiting, Accept, Sending };
    // Sending `items` (several go together; `what` names them, "Notes in
    // Personal"; `note` is shown under the status), or receiving (items ignored).
    BeamSessionScene(bool sending, beam::Transport t, std::vector<beam::Item> items = {}, Demo demo = Demo::None,
                     std::string what = std::string(), std::string note = std::string());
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
    std::string what() const;   // "“Groceries”", "12 contacts"
    beam::Transport transport_;
    std::vector<beam::Item> items_;
    std::string what_, note_;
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
