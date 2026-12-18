#pragma once
// One clipboard for all of Folio (copy, cut and paste in the text editor;
// Copy in Passwords and the generator; Paste in password fields).
//
// It lives in memory only: never written to the SD card, cleared when Folio
// closes. A secret (a password) is cleared on its own 60 seconds after it was
// copied, and wiped from memory when it goes (SecureString).

#include <string>

#include "core/SecureMem.hpp"

namespace clipboard {

constexpr int kSecretSeconds = 60;

void set(const std::string& text, bool secret = false);
bool empty();
bool isSecret();
// The text (empty when there is none). Copy it into a SecureString if it may
// be a secret.
const SecureString& text();
void clear();
// Called every frame by App: clears a secret once its time is up.
void tick();

} // namespace clipboard
