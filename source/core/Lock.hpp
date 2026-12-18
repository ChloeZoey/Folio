#pragma once
// Password lock: a PIN, a 3x3 pattern or a password typed on the full
// keyboard, stored only as a salted
// PBKDF2-SHA256 hash in settings.json. When data encryption is on, unlocking
// also derives the key for the encrypted data files.

#include <string>

#include "core/Busy.hpp"

namespace lock {

enum Type { None = 0, Pin = 1, Pattern = 2, Password = 3 };

Type type();
bool enabled();

// The slow calls below (key derivation, re-encrypting) report progress; run
// them with App::runBusy.

// Checks a PIN ("1234"), pattern ("0-4-8-5") or password. Slow on purpose (~0.5 s on an Old 3DS).
// On success with encryption on, the data key is derived and kept in memory.
bool verify(const std::string& secret, const Progress& progress = Progress());

// Replaces the lock. With encryption on, re-encrypts all data under the new key.
bool set(Type type, const std::string& secret, const Progress& progress = Progress());
// Removes the lock (refused while encryption is on).
bool clear();

// Wrong-guess throttling: after 5 misses, wait 30 s (doubling each time).
void noteFailure();
void noteSuccess();
int secondsLocked();     // > 0 while guesses are blocked
int failures();

// The lock screen sets this while it is up, so it is never stacked twice.
bool showing();
void setShowing(bool on);

// Turns data encryption on or off. Needs the current secret (already verified).
bool setEncryption(bool on, const std::string& secret, const Progress& progress = Progress());

} // namespace lock
