#pragma once
// User preferences, persisted to settings.json.

#include <string>

struct Settings {
    // General
    bool use24h = false;
    bool dayFirst = false;         // dates as "16 Dec" instead of "Dec 16" (date::setDayFirst)
    std::string currency = "$";    // Expenses' symbol until it has its own (expenses.json)
    bool sounds = true;
    int theme = 0;                 // 0 = light, 1 = dark, 2 = auto (dark 8 PM - 7 AM)
    bool homeGlance = true;        // home screen top: today at a glance (alarm, events, to-dos...)
    int inputMethod = 0;           // text entry: 0 = keyboard, 1 = handwriting
    bool wordSuggestions = true;   // keyboard suggestion bar (learns your words)
    bool batteryReminder = true;   // offer a backup when the battery runs low
    bool shakeToUndo = true;       // text editor: shake the console to undo typing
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
    bool lockOnLid = false;        // lock as soon as the lid closes (sleep or not)
    int lockIterations = 10000;    // PBKDF2 rounds used for lockHash and the data key

    // Advanced: encrypt data files with a key derived from the password.
    bool encryptData = false;
    std::string encSalt;           // hex; salt for the data key (separate from lockSalt)

    // Apps with their own password (Passwords, 2FA Codes, and Journal and
    // Expenses when protected; see core/AppVault). Their data is in *.vault files.
    bool passwordsWarned = false;  // the first-use warning was read and acknowledged
    bool codesWarned = false;      // the same for 2FA Codes (with the clock warning)
    int otpCorrection = 0;         // seconds added to the console clock for 2FA codes
    static constexpr int kVaults = 4;          // AppVault::Id
    int vaultFails[kVaults] = {};              // wrong passwords in a row (throttling, as for the lock)
    long long vaultBlockedUntil[kVaults] = {}; // console-clock ms

    // Password generator (not secret: only how it generates).
    int genMode = 0;               // 0 random, 1 passphrase
    int genLength = 20;
    bool genLetters = true, genDigits = true, genSymbols = true, genAvoid = true;
    int phraseWords = 5;
    int phraseSep = 1;             // pwgen::kSeparators index ("-")
    bool phraseCaps = false, phraseExtra = false;

    // Not saved: settings.json didn't exist when load() ran (Folio's first
    // start, or the file was deleted), so App picks defaults from the console.
    bool firstRun = false;
    int myCard = 0;                // Contacts: the id of the user's own card ("This is me"), 0 = none

    void load();
    bool save() const;
};

Settings& settings();
