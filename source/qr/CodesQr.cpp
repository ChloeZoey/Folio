#include "qr/CodesQr.hpp"

#include <cstdio>
#include <memory>
#include <vector>

#include "apps/VaultStore.hpp"
#include "core/App.hpp"
#include "core/Sound.hpp"
#include "qr/QrContent.hpp"
#include "qr/QrFormats.hpp"
#include "qr/QrImage.hpp"
#include "qr/QrScanScene.hpp"
#include "qr/QrShare.hpp"
#include "scenes/DialogScene.hpp"

namespace codesqr {

namespace {
std::string label(const otp::Account& a)
{
    if (!a.issuer.empty() && !a.name.empty()) return a.issuer + " (" + a.name + ")";
    if (!a.issuer.empty()) return a.issuer;
    return a.name.empty() ? "Account" : a.name;
}

std::string details(const otp::Account& a)
{
    char b[96];
    if (a.counterBased) snprintf(b, sizeof b, "Counter-based, %d digits, %s", a.digits, otp::algoName(a.algo));
    else snprintf(b, sizeof b, "Every %d s, %d digits, %s", a.period, a.digits, otp::algoName(a.algo));
    return b;
}

void problem(App& app, const std::string& what)
{
    sound::play(Sfx::Error);
    app.push(std::make_unique<DialogScene>("Not a 2FA setup code", what, "OK", nullptr, nullptr, false));
}

// Accounts held by a pending dialog: wiped when it goes, whatever the answer.
struct Pending {
    std::vector<otp::Account> accounts;
    ~Pending() { for (auto& a : accounts) vault::wipe(a.secret); }
};
} // namespace

void scan(App& app, u32 accent, Guard guard, Add add)
{
    sound::play(Sfx::Open);
    app.push(std::make_unique<QrScanScene>("Scan a 2FA setup code", accent,
        [add](App& a, std::string& text) { offer(a, text, add); }, std::move(guard)));
}

void offer(App& app, std::string& text, Add add)
{
    const qr::Kind kind = qr::classify(text);
    auto pending = std::make_shared<Pending>();
    std::string title, msg;
    if (kind == qr::Kind::Otp) {
        otp::Account acc;
        std::string why;
        const bool ok = otp::parseUri(text, acc, why);
        qrimg::wipe(text);
        if (!ok) { vault::wipe(acc.secret); problem(app, "It's an otpauth:// link Folio can't use: " + why + "."); return; }
        title = "Add this account?";
        msg = label(acc) + "\n" + details(acc) + "\n\nCheck the website's name before adding it.";
        pending->accounts.push_back(std::move(acc));
    } else if (kind == qr::Kind::OtpMigration) {
        qr::Migration m;
        std::string why;
        const bool ok = qr::parseMigration(text, m, why);
        qrimg::wipe(text);
        if (!ok || m.accounts.empty()) {
            for (auto& a : m.accounts) vault::wipe(a.secret);
            problem(app, "It's a Google Authenticator export Folio can't read" + (why.empty() ? std::string() : ": " + why) + ".");
            return;
        }
        char head[80];
        snprintf(head, sizeof head, "Add %d account%s?", (int)m.accounts.size(), m.accounts.size() == 1 ? "" : "s");
        title = head;
        msg = "From a Google Authenticator export:";
        for (size_t i = 0; i < m.accounts.size(); i++) {
            if (i == 6) { msg += "\n… and " + std::to_string(m.accounts.size() - 6) + " more"; break; }
            msg += "\n" + label(m.accounts[i]);
        }
        if (m.skipped) msg += "\n(" + std::to_string(m.skipped) + " Folio can't use are left out.)";
        if (m.batchSize > 1) {
            char b[96];
            snprintf(b, sizeof b, "\nThis is code %d of %d: scan the others too.", m.batchIndex + 1, m.batchSize);
            msg += b;
        }
        pending->accounts.swap(m.accounts);
    } else {
        qrimg::wipe(text);
        problem(app, std::string("This QR code is ") + (kind == qr::Kind::Text ? "text" : qr::kindName(kind)) +
                         ", not a 2FA setup code. A website's 2FA setup page shows the right one (it starts with "
                         "otpauth://).");
        return;
    }
    sound::play(Sfx::Open);
    app.push(std::make_unique<DialogScene>(title, msg, "Add", "Cancel", [pending, add](App& a, bool ok) {
        if (!ok) return;
        for (auto& acc : pending->accounts) add(a, acc);
    }));
}

void exportAccount(App& app, const otp::Account& acc, Guard guard)
{
    otp::Account copy = acc;
    auto pending = std::make_shared<Pending>();
    pending->accounts.push_back(std::move(copy));
    sound::play(Sfx::Open);
    app.push(std::make_unique<DialogScene>("Export to a phone?",
        "This shows " + label(acc) + "'s secret key as a QR code. Anyone who sees or photographs it can make your "
        "sign-in codes. Scan it only with your own authenticator app, where no one is looking. It stays hidden until "
        "you tap Show, and hides itself after a minute.",
        "Continue", "Cancel", [pending, guard](App& a, bool ok) {
            if (!ok || pending->accounts.empty()) return;
            qrshare::ShareItem it;
            it.kind = "2FA account (for an authenticator app)";
            it.title = label(pending->accounts[0]);
            it.text = qrfmt::otpauthUri(pending->accounts[0]);
            it.secret = true;
            it.guard = guard;
            qrshare::show(a, std::move(it));
        }, true));
}

} // namespace codesqr
