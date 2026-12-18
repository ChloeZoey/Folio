#pragma once
// The screens every app with its own password shares (Passwords, 2FA Codes,
// and Journal and Expenses when protected; see core/AppVault):
//   VaultPasswordScene  unlock, check or choose the app's password on the
//                       full keyboard for secrets (nothing is learned)
//   VaultWarningScene   a warning to read to the end and acknowledge
//   VaultGate           drives them for an app scene: first-use warning,
//                       choosing a password, asking for it on every open,
//                       locking again after sleep, HOME or 2 minutes idle,
//                       change password, forgotten password, and turning
//                       protection on or off (Journal, Expenses).

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <3ds/types.h>

#include "core/AppVault.hpp"
#include "core/Scene.hpp"
#include "core/SecureMem.hpp"
#include "ui/Icons.hpp"

class InputMethod;

struct VaultExtra {
    std::string label;                    // in the password screen's "..." menu
    std::function<void(App&)> run;
    bool closes = false;                  // closes the password screen first
};

class VaultPasswordScene : public Scene {
public:
    enum Mode { Unlock, Check, Create };
    enum class Outcome { Ok, Cancelled };
    // Unlock opens the vault (the key stays in AppVault); Check only checks
    // the password; Create asks for a new one twice and hands it back.
    using Callback = std::function<void(App& app, Outcome outcome, const std::string& secret)>;

    VaultPasswordScene(AppVault& vault, Mode mode, std::string heading, IconId icon, u32 accent, Callback onDone,
                       std::vector<VaultExtra> extras = {});
    ~VaultPasswordScene() override;

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return vault_.appName(); }
    bool usesFocus() const override { return true; }
    bool handlesStart() const override { return true; }

private:
    void submit(App& app);
    void finish(App& app, Outcome outcome, const std::string& secret);
    void fail(const std::string& message);
    void clearEntry();

    AppVault& vault_;
    Mode mode_;
    std::string heading_;
    IconId icon_;
    u32 accent_;
    Callback onDone_;
    std::vector<VaultExtra> extras_;
    std::unique_ptr<InputMethod> keyboard_;
    SecureString entry_, first_;   // wiped on every clear and when the screen closes
    std::string message_;
    bool reveal_ = false;
    int held_ = -1;        // bar button held: 0 Show, 1 More, 2 OK, 3 Paste
    int checking_ = 0;     // frames until the slow check runs
    float shake_ = 0;
    bool done_ = false;
};

struct WarnSection {
    const char* heading;
    const char* body;
};

class VaultWarningScene : public Scene {
public:
    // mustRead: the button stays off until the text was scrolled to the end,
    // and B leaves (ack = false). Otherwise it is just shown again.
    using Callback = std::function<void(App& app, bool acknowledged)>;
    VaultWarningScene(std::string heading, IconId icon, u32 accent, std::vector<WarnSection> sections, bool mustRead,
                      Callback onDone, std::vector<VaultExtra> extras = {});

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return mustRead_ ? "Please read" : heading_.c_str(); }
    bool usesFocus() const override { return false; }

private:
    struct Line { std::string text; float scale; bool heading; float y; };
    void layout(Gfx& g);
    void finish(App& app, bool ack);

    std::string heading_;
    IconId icon_;
    u32 accent_;
    std::vector<WarnSection> sections_;
    bool mustRead_;
    Callback onDone_;
    std::vector<VaultExtra> extras_;
    std::vector<Line> lines_;
    float contentH_ = 0;
    float scroll_ = 0, velocity_ = 0;
    bool readToEnd_ = false;
    int held_ = -1;
    int lastTouchY_ = 0;
    bool done_ = false;
};

struct GateSpec {
    AppVault::Id id;
    IconId icon;
    u32 accent;
    bool optional = false;                 // Journal, Expenses: only while protected
    bool* warned = nullptr;                // first-use warning acknowledged (settings)
    std::vector<WarnSection> warning;      // the first-use warning (empty: none)
    std::string emptyText;                 // contents of a new, empty file
    std::string plainFile;                 // optional apps: their unprotected file ("journal.json")
    std::function<SecureString()> dump;    // optional apps: everything as text, for protecting
    std::function<bool(const std::string&)> writePlain;   // optional apps: back to the plain file
    std::vector<VaultExtra> extras;        // more for the "..." menu (Passwords: the generator)
    std::function<void()> onOpen;          // unlocked: load the data from the vault
    std::function<void()> onClose;         // locked or left: wipe the data
};

class VaultGate {
public:
    explicit VaultGate(GateSpec spec);
    ~VaultGate();   // leaving the app: the key and the data are wiped

    // Call first in the scene's update. True when the app's content may run
    // (unlocked, or an optional app that isn't protected). Otherwise it has
    // pushed (or is waiting for) the warning or password screen.
    bool update(App& app, const Input& in);
    // The content may be drawn (otherwise draw drawLocked*).
    bool ready() const;
    void drawLockedTop(Gfx& g) const;
    void drawLockedBottom(Gfx& g) const;

    AppVault& vault() const { return AppVault::get(spec_.id); }
    bool isProtected() const { return vault().onCard() || vault().isOpen(); }

    // Menu items.
    void changePassword(App& app);
    void showWarning(App& app);            // read the first-use warning again
    void protect(App& app);                // optional apps: turn protection on
    void unprotect(App& app);              // optional apps: turn it off
    void deleteEverything(App& app);       // forgotten password: start over

private:
    std::vector<VaultExtra> extras();
    void opened();

    GateSpec spec_;
    bool asking_ = false;      // one of our screens is up
    bool leave_ = false;       // cancelled: leave the app
    bool wasOpen_ = false;
    bool forgot_ = false;      // "Forgot the password?" picked on the password screen
};

// The first-use warnings (shared with the help text).
std::vector<WarnSection> passwordsWarning();
std::vector<WarnSection> codesWarning();
