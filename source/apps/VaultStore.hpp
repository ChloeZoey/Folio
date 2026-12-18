#pragma once
// Saved logins (Passwords) and 2FA accounts (2FA Codes). Each lives in its own
// file encrypted with that app's own password (core/AppVault): decrypted into
// memory only while the app is open and unlocked, wiped when it closes.
//
// Nothing else in Folio reads them: Find, the home screen summary, Transfer's
// pages and the trace log don't know they exist. Backups copy the encrypted
// files as they are.

#include <cstdint>
#include <string>
#include <vector>

#include "apps/VaultMath.hpp"

struct Login {
    int id = 0;
    std::string title;      // "Library card"
    std::string username;
    std::string password;
    std::string website;
    std::string notes;
    long long modified = 0;   // console-clock ms
};

struct OtpEntry {
    int id = 0;
    otp::Account account;
};

namespace logins {
std::vector<Login>& all();     // sorted by title; empty unless Passwords is unlocked
Login* find(int id);
int newId();
void sort();
bool save();                   // sealed with the Passwords key (AppVault::write)
// Called by the app when it unlocks / closes.
bool load();                   // false if the decrypted file isn't valid
void wipe();
void seedDemo();               // FAKE entries for screenshots (never saved)
}

namespace codes {
std::vector<OtpEntry>& all();  // in the user's order; empty unless 2FA Codes is unlocked
OtpEntry* find(int id);
int newId();
bool save();
bool load();
void wipe();
void seedDemo();
}

namespace vault {
// Overwrite a string's characters before freeing it (best effort).
void wipe(std::string& s);
// mbedtls HMAC for otp::hotp/totp.
bool hmac(otp::Algo algo, const uint8_t* key, size_t keyLen, const uint8_t* msg, size_t msgLen, uint8_t* out,
          size_t* outLen);
// The current code (and the next one) for an account, from UTC seconds.
bool code(const otp::Account& a, int64_t unixSeconds, uint32_t& now, uint32_t* next = nullptr);
}
