#pragma once
// What Folio puts into the QR codes it shows (no 3DS APIs; host-tested in
// tests/qr_test.cpp), in the forms phone cameras recognise:
//
//   contact  vCard 3.0 (BEGIN:VCARD ... END:VCARD): iOS and Android cameras
//            offer "Add contact"
//   event    a bare VEVENT (BEGIN:VEVENT ... END:VEVENT), as ZXing and most QR
//            generators write it: Android (ZXing, Google Lens) and iOS offer
//            "Add to calendar". Times in UTC ("Z") when Folio knows its time
//            zone, otherwise floating local times; all-day events as dates
//   Wi-Fi    WIFI:T:WPA;S:name;P:password;;  (ZXing's format; \ escapes
//            \ ; , : ")
//   note     plain text; a note that is only a link becomes the link
//   list     plain text: the name, then "☐ item" / "☑ item" lines (phones
//            don't act on VTODO)
//   2FA      otpauth://totp/Issuer:name?secret=...&issuer=... (Key URI format)
//
// encodeForScreen() makes the code (Project Nayuki's encoder) at error
// correction M, or L if M doesn't fit, and refuses codes too dense to scan
// off the top screen.

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "apps/QrContent.hpp"
#include "apps/VaultMath.hpp"

namespace qrfmt {

std::string vcard(const qr::Card& c);
// The event's date and times are local; with zoneKnown they are written in
// UTC (utcOffsetMinutes east of UTC, daylight saving included).
std::string vevent(const qr::EventInfo& e, bool zoneKnown, int utcOffsetMinutes);
// type: "WPA", "WEP" or "nopass".
std::string wifi(const std::string& ssid, const std::string& password, const std::string& type, bool hidden);
std::string wifiEscape(const std::string& s);
std::string noteText(const std::string& body);
std::string listText(const std::string& name, const std::vector<std::pair<std::string, bool>>& items);
std::string otpauthUri(const otp::Account& a);
std::string uriEscape(const std::string& s);   // percent-encodes all but A-Z a-z 0-9 - . _ ~

// ------------------------------------------------------------- the code
// Densest code that still reads off the top screen: 2 pixels a module on its
// 240 lines with the 4-module quiet zone on both sides (version 23: 109
// modules + 8 = 117).
constexpr int kMaxScreenVersion = 23;

struct Fit {
    int version = 0;
    int size = 0;          // modules a side, without the quiet zone
    bool lowEcc = false;   // L (7%) instead of M (15%)
    std::vector<uint8_t> modules;   // size * size, 1 = dark
    bool dark(int x, int y) const { return modules[(size_t)y * size + x] != 0; }
    void wipe();
};
bool encodeForScreen(const std::string& text, Fit& out, int maxVersion = kMaxScreenVersion);

// Whole pixels a module for a code of `size` modules plus the quiet zone in
// `pixels` (the top screen's 240 lines): the most that fits, at most `cap`.
int modulePixels(int size, int pixels, int cap);

} // namespace qrfmt
