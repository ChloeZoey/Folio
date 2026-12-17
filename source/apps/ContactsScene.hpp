#pragma once
// Contacts: searchable list with an A-Z rail on the touch screen, the full
// contact card on top. Y (or a long press) opens the contact's actions
// and import/export (vCard). The D-pad moves through the list, the Circle
// Pad scrolls a long card.

#include <string>
#include <vector>

#include "core/Scene.hpp"
#include "ui/Widgets.hpp"
#include "ui/ListView.hpp"
#include "ui/TopScroll.hpp"

class ContactsScene : public Scene {
public:
    ContactsScene();
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Contacts"; }
    void onResume(App& app) override { (void)app; refresh(); }

private:
    void refresh();
    int selectedIndex() const;     // into contacts::all(), or -1
    void menu(App& app);

    std::string filter_;
    std::vector<int> rows_;
    ListView list_;
    TopScroll card_;               // the selected contact's details on top
    int held_ = -1;
    int railLetter_ = -1;          // letter being touched on the rail
    BackButton back_;   // touch twin of B
};

class ContactEditScene : public Scene {
public:
    ContactEditScene(int contactId, bool isNew);
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return isNew_ ? "New Contact" : "Edit Contact"; }

private:
    void editField(App& app, int field);
    void close(App& app);

    int id_;
    bool isNew_;
    ListView fields_;
    int held_ = -1;
};

// Initials in a colored circle (shared with Calendar birthdays).
class Gfx;
struct Contact;
void drawAvatar(Gfx& g, const Contact& c, float cx, float cy, float r);
