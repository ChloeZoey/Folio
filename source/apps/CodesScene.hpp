#pragma once
// 2FA Codes: TOTP (RFC 6238) and HOTP (RFC 4226) sign-in codes, behind the
// app's own password (core/AppVault, apps/VaultUi). Codes come from the 3DS
// clock, turned into UTC with the time zone set in Folio and a manual clock
// correction; the UTC time is always on screen to check against a phone.

#include <cstdint>
#include <string>
#include <vector>

#include "apps/VaultUi.hpp"
#include "core/Scene.hpp"
#include "core/SecureMem.hpp"
#include "ui/ListView.hpp"
#include "ui/Widgets.hpp"

class CodesScene : public Scene {
public:
    CodesScene();
    ~CodesScene() override;
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "2FA Codes"; }
    void onResume(App& app) override { (void)app; refreshCodes(true); }

    void requestAdd() { pendingAdd_ = true; }   // quick action: after unlocking
    // An otpauth link read by the QR Scanner: offered for a yes or no after unlocking.
    void requestScanned(const std::string& uri) { pendingScan_ = uri; }

private:
    struct Shown {
        int id = 0;
        uint64_t counter = UINT64_MAX;   // what the codes were computed for
        SecureString now, next;          // grouped digits
    };
    void refreshCodes(bool force);
    void wipeCodes();
    int selectedId() const;
    void add(App& app);
    void accountMenu(App& app, int id);
    void appMenu(App& app);
    static void help(App& app);

    VaultGate gate_;
    ListView list_;
    std::vector<Shown> shown_;
    int64_t utcMs_ = 0;
    int held_ = -1;
    bool pendingAdd_ = false;
    std::string pendingScan_;   // wiped (qr/CodesQr)
    bool wasReady_ = false;
    bool clockWarned_ = false;
    BackButton back_;
};

class ClockCorrectionScene : public Scene {
public:
    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    const char* title() const override { return "Clock correction"; }
    bool usesFocus() const override { return true; }

private:
    int held_ = -1;
    BackButton back_;
};

// UTC now, from the console clock, Folio's time zone and the correction.
int64_t codesUtcMs();
