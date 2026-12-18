#pragma once
// An app's own password and encryption layer: Passwords and 2FA Codes always
// have one; Journal and Expenses can opt in ("Protect with a password").
//
// Two layers on the SD card:
//   inner  always: AES-256-GCM with a key from the app's password
//          (PBKDF2-HMAC-SHA256, salt and iteration count in the file header;
//          see apps/VaultFile.hpp). A wrong password fails GCM authentication;
//          no password hash is stored.
//   outer  only while Folio's data encryption is on: the inner bytes go
//          through core/PrivateStore like any other private file. Folio's
//          rekeys add, remove or change this layer only (datastores::rekey
//          copies the .vault files as they are), so they never need the app
//          passwords.
//
// The derived key lives in memory only while the app is open and unlocked.
// close() wipes it; so do the console sleeping or going to HOME, and
// kIdleSeconds without input (see keepAlive, which App runs every frame
// through tickAll, whatever screen is on top). Closing also runs the app's
// onLock (VaultGate: wipe the decrypted data) at once.

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "apps/VaultFile.hpp"
#include "core/Busy.hpp"

class AppVault {
public:
    enum Id { Passwords = 0, Codes = 1, Journal = 2, Expenses = 3 };
    static constexpr int kIdleSeconds = 120;
    static constexpr int kMinPassword = 8;

    static AppVault& get(Id id);

    Id id() const { return id_; }
    const char* file() const { return file_; }       // "passwords.vault"
    const char* appName() const { return name_; }    // "Passwords"

    // The app's encrypted file exists (for Journal and Expenses: protection is on).
    bool onCard() const;
    bool isOpen() const { return open_; }

    enum class Result { Ok, Wrong, Throttled, Damaged, Missing, Unreadable };
    // Derives the key (slow: run it with App::runBusy) and opens the file with
    // it. Wrong guesses are throttled (persisted in settings).
    Result unlock(const std::string& password, const Progress& progress = Progress());
    // The password is right (for changing it or removing protection). Slow.
    bool verify(const std::string& password, const Progress& progress = Progress());

    // While open: read the decrypted contents, or save new ones (sealed and
    // written in the background, never as plain text).
    bool read(std::string& plain) const;
    bool write(const std::string& plain);

    // A new file with this password and contents. Written and read back (so a
    // failure leaves any old file alone) before it returns; then it is open.
    bool create(const std::string& password, const std::string& plain, const Progress& progress = Progress());
    // Re-encrypts the inner layer under a new password (new salt). Needs it open.
    bool changePassword(const std::string& newPassword, const Progress& progress = Progress());
    // Deletes the file (forgotten password, or protection removed) and closes.
    bool removeFile();

    // Wipes the key, then (if it was open) runs onLock so the app wipes its
    // decrypted data too, and asks for the frame's text to be scrubbed.
    void close();
    // Run by close() while it was open: the app's data wipe (VaultGate sets it).
    void setOnLock(std::function<void()> onLock) { onLock_ = std::move(onLock); }
    // Call every frame the app is up, with whether there was input. Closes
    // (and returns false) after kIdleSeconds without input, or once the
    // console slept or went to HOME since it was opened.
    bool keepAlive(bool hadInput);
    // keepAlive for every open vault (App, every frame). True if one of them
    // closed itself just now.
    static bool tickAll(bool hadInput);
    // It closed itself (idle, sleep, HOME) since the last call.
    bool takeLockedItself() { const bool was = lockedItself_; lockedItself_ = false; return was; }

    int secondsBlocked() const;   // > 0 while wrong guesses are being throttled
    int failures() const;

    // Debug screenshots: open without a password or file; write() saves nothing.
    void openDemo();
    bool demo() const { return demo_; }

    // The console's crypto (mbedtls) for vaultfile.
    static vaultfile::Crypto crypto();

private:
    AppVault(Id id, const char* file, const char* name) : id_(id), file_(file), name_(name) {}
    bool readInner(std::string& inner, Result& why) const;
    void noteFailure();
    void noteSuccess();
    void opened(vaultfile::Key& key, const vaultfile::Header& h);   // takes the key (swapped out)
    void wipeKey();

    Id id_;
    const char* file_;
    const char* name_;
    bool open_ = false;
    bool demo_ = false;
    bool lockedItself_ = false;
    std::function<void()> onLock_;
    vaultfile::Key key_;
    vaultfile::Header header_;
    uint64_t lastInputMs_ = 0;
    unsigned awayEpoch_ = 0;
};
