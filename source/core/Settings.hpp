#pragma once
// User preferences, persisted to settings.json.

#include <string>

struct Settings {
    // General
    bool use24h = false;
    bool sounds = true;
    int theme = 0;                 // 0 = light, 1 = dark, 2 = auto (dark 8 PM - 7 AM)
    bool homeGlance = true;        // home screen top: today at a glance (alarm, events, to-dos...)
    int inputMethod = 0;           // text entry: 0 = keyboard, 1 = handwriting
    bool wordSuggestions = true;   // keyboard suggestion bar (learns your words)
    int timerSound = 0;            // ringtone for finished timers (sound::toneName); alarms pick their own

    // Time zone of the console clock, for world clocks (minutes from UTC).
    bool homeZoneSet = false;
    int homeUtcOffset = 0;
    bool homeDst = false;          // daylight saving adds an hour

    // Password lock (see core/Lock). lockType: 0 none, 1 PIN, 2 pattern.
    int lockType = 0;
    std::string lockSalt;          // hex
    std::string lockHash;          // hex PBKDF2-SHA256
    int lockAfterMinutes = 5;      // re-lock after sleep longer than this; 0 = always
    int lockIterations = 10000;    // PBKDF2 rounds used for lockHash and the data key

    // Advanced: encrypt data files with a key derived from the password.
    bool encryptData = false;
    std::string encSalt;           // hex; salt for the data key (separate from lockSalt)

    // Passwords and 2FA Codes (their data is in passwords.vault / codes.vault,
    // encrypted with each app's own password: see apps/VaultStore).
    bool passwordsWarned = false;  // the first-use warning was read and acknowledged
    bool codesWarned = false;      // the same for 2FA Codes (with the clock warning)
    int otpCorrection = 0;         // seconds added to the console clock for 2FA codes
    int passwordsFails = 0;        // wrong app passwords in a row (throttling, as for the lock)
    long long passwordsBlockedUntil = 0;   // console-clock ms
    int codesFails = 0;
    long long codesBlockedUntil = 0;

    void load();
    bool save() const;
};

Settings& settings();
