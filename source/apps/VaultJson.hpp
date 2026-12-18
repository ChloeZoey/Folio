#pragma once
// The JSON inside the Passwords and 2FA Codes vaults (apps/VaultStore holds
// the decrypted lists while the app is open). Pure logic over jansson,
// host-tested (tests/wipe_test.cpp checks that a load, edit, save and lock
// leaves no secret in freed or live heap memory).
//
//   passwords.vault: {"logins": [{"id", "title", "username", "password",
//                                  "website", "notes", "modified"}]}
//   codes.vault:     {"codes": [{"id", "issuer", "name", "secret", "algo",
//                                 "digits", "period", "hotp", "counter"}]}
//
// Strings go straight from jansson's values into SecureStrings (no
// std::string in between), and the text made by save is a SecureString
// whose jansson buffer is wiped before it is freed.

#include <string>
#include <vector>

#include "apps/VaultStore.hpp"
#include "core/SecureMem.hpp"

namespace vaultjson {

// False (and nothing added) if the text isn't a valid vault document.
bool parseLogins(const std::string& text, std::vector<Login>& out);
SecureString dumpLogins(const std::vector<Login>& all);   // empty on failure

bool parseCodes(const std::string& text, std::vector<OtpEntry>& out);
SecureString dumpCodes(const std::vector<OtpEntry>& all);

// Wipes every string and frees the list (zeroed as it is freed).
void wipe(std::vector<Login>& all);
void wipe(std::vector<OtpEntry>& all);

} // namespace vaultjson
