#pragma once
// Passwords: saved logins (title, username, password, website, notes) behind
// the app's own password (core/AppVault, apps/VaultUi). A searchable list
// sorted by title; the login screen shows the password as dots until Show
// (hidden again after 30 s or on leaving). The generator opens from here even
// while locked.

#include <string>
#include <vector>

#include "apps/VaultUi.hpp"
#include "core/Scene.hpp"
#include "core/SecureMem.hpp"
#include "ui/ListView.hpp"
#include "ui/Widgets.hpp"

class PasswordsScene : public Scene {
public:
    PasswordsScene();
    ~PasswordsScene() override;
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Passwords"; }
    void onResume(App& app) override { (void)app; refresh(); }

    void requestNew() { pendingNew_ = true; }   // quick action: after unlocking

private:
    void refresh();
    int selectedId() const;
    void menu(App& app);
    void newLogin(App& app);
    static void help(App& app);

    VaultGate gate_;
    SecureString filter_;   // the search can name a login: wiped when it locks
    std::vector<int> rows_;   // login ids
    ListView list_;
    int held_ = -1;
    bool pendingNew_ = false;
    bool wasReady_ = false;
    int revealId_ = 0;        // the login whose password the top screen shows (0: none)
    float revealLeft_ = 0;
    void hide();
    BackButton back_;
};

class LoginScene : public Scene {
public:
    LoginScene(int id, bool isNew);
    ~LoginScene() override;
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return isNew_ ? "New login" : "Login"; }

private:
    void editField(App& app, int field);
    void close(App& app);

    int id_;
    bool isNew_;
    ListView fields_;
    int held_ = -1;
    bool reveal_ = false;
    float revealLeft_ = 0;   // seconds until it hides again
};

void openGenerator(App& app);   // from the launcher, without the Passwords password
