#pragma once
// The QR Scanner app: scan a code with the outer camera and see what it
// holds (a link, contact, event, Wi-Fi network, 2FA setup code or text) with
// the one or two things worth doing with it; or make a code for a phone.
// Nothing is kept: no history, and what was read is wiped on leaving it.

#include <string>

#include "core/Scene.hpp"
#include "qr/QrCamera.hpp"
#include "qr/QrContent.hpp"
#include "ui/TopScroll.hpp"
#include "ui/Widgets.hpp"

class QrScannerScene : public Scene {
public:
    QrScannerScene();
    ~QrScannerScene() override;

    void update(App& app, const Input& in, float dt) override;
    void drawTop(Gfx& g) override;
    void drawBottom(Gfx& g) override;
    void drawOffscreen(Gfx& g) override;
    const char* title() const override { return "QR Scanner"; }
    bool showsStatusBar() const override { return !scanning_; }
    void help(App& app);

private:
    enum class Act { OpenBrowser, SaveNote, AddContact, AddEvent, OpenCodes, ShowPassword, ScanAgain };
    void scanAgain();
    void got(std::string& text);   // takes and wipes text
    void clearResult();
    void act(App& app, Act a);
    void saveNote(App& app, const std::string& body);
    void makeMenu(App& app);
    int actionCount() const;
    Act action(int i) const;
    const char* actionLabel(int i) const;

    QrCamera cam_;
    bool scanning_ = true;
    float time_ = 0;

    std::string text_;      // what was read (cleaned)
    qr::Kind kind_ = qr::Kind::Text;
    qr::Link link_;
    qr::Card card_;
    qr::EventInfo event_;
    qr::Wifi wifi_;
    bool showPassword_ = false;
    std::string otpLabel_;   // "Example Mail (alex@...)" or "3 accounts"
    std::string otpProblem_;

    TopScroll scroll_;
    int held_ = -1;
    BackButton back_;
};
