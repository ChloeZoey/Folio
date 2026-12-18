#pragma once
// QR codes in 2FA Codes (used only from CodesScene while it is unlocked):
// "Scan QR code" in Add, codes handed over by the QR Scanner app, and
// "Export to phone (QR)" for one account.

#include <functional>
#include <string>

#include <3ds/types.h>

#include "apps/VaultMath.hpp"

class App;
struct Input;

namespace codesqr {

using Guard = std::function<bool(const Input&)>;          // the app's lock (keepAlive)
using Add = std::function<void(App&, otp::Account&)>;     // saves one account (and wipes nothing)

// The scanner; what it reads goes to offer().
void scan(App& app, u32 accent, Guard guard, Add add);
// otpauth:// (one account) or otpauth-migration:// (Google Authenticator's
// export: several): shown for a yes or no before anything is saved. Anything
// else is refused with a message. text is wiped.
void offer(App& app, std::string& text, Add add);
// The account as an otpauth:// QR code for a phone: a warning first, then
// the code hidden until tapped, hidden again after 60 s.
void exportAccount(App& app, const otp::Account& a, Guard guard);

} // namespace codesqr
