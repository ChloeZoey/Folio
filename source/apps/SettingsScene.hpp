#pragma once
// Settings: clock format, sounds, time zone, the password lock, and an
// Advanced page (the only place data encryption can be turned on).

#include "core/Scene.hpp"
#include "ui/Widgets.hpp"
#include "ui/ListView.hpp"

// Backs everything up now (with the busy popup), then says how it went.
// Settings › Backup & restore and the low-battery reminder.
void backUpNow(App& app);

class SettingsScene : public Scene {
public:
    SettingsScene();
    void selectAbout();      // debug: select the About Folio row
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Settings"; }
    void onResume(App&) override { countBackups(); }

private:
    void activate(App& app, int row);
    void countBackups();
    void lockMenu(App& app);
    void backupMenu(App& app);
    ListView list_;
    BackButton back_;   // touch twin of B
    int backups_ = 0;   // shown on the Backup row
};

class AdvancedScene : public Scene {
public:
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Advanced"; }
    bool usesFocus() const override { return true; }

private:
    void toggleEncryption(App& app);
    int held_ = -1;
    BackButton back_;   // touch twin of B
};
