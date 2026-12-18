#pragma once
// What a scanned QR code says (no 3DS APIs; host-tested in tests/qr_test.cpp):
// cleaning the decoded bytes into safe text, telling the kind of content
// apart, and reading Wi-Fi, contact (vCard 2.1/3.0/4.0, MECARD), event
// (iCalendar VEVENT, vCalendar 1.0), link and Google Authenticator export
// (otpauth-migration) payloads.
//
// QR codes come from anywhere: everything here assumes the input is hostile.
// Text is bounded (kMaxText), fields are capped, and parsers never index past
// what they were given.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "apps/VaultMath.hpp"

namespace qr {

constexpr size_t kMaxText = 4000;   // a whole decoded code (as long as a note)

// Decoded bytes to clean UTF-8: read as UTF-8 when they are valid UTF-8 (or
// the code says so: ECI 26), otherwise as ISO-8859-1, QR's default (Shift-JIS,
// ECI 20, keeps only ASCII). Control characters other than newline and tab,
// bidirectional-override and zero-width characters (which can disguise a
// link) are dropped, CRLF becomes LF, and the result is trimmed and cut to
// maxBytes without splitting a character.
std::string sanitize(const std::string& raw, uint32_t eci = 0, size_t maxBytes = kMaxText);

enum class Kind { Text, Url, Contact, Event, Wifi, Otp, OtpMigration };
Kind classify(const std::string& text);
const char* kindName(Kind k);   // "Website link", "Contact", ...

// ------------------------------------------------------------------ Wi-Fi
// WIFI:T:WPA;S:name;P:password;H:true;;  (fields in any order; \ escapes
// \ ; , : and "; a value in double quotes loses them).
struct Wifi {
    std::string ssid;
    std::string password;
    std::string type;          // "WPA", "WEP", "nopass", ... as written (uppercased)
    bool hidden = false;
    bool enterprise = false;   // WPA2-EAP (E:, I:, A: fields): needs more than a password
};
bool parseWifi(const std::string& text, Wifi& out);
std::string wifiSecurity(const Wifi& w);   // "WPA/WPA2/WPA3", "WEP", "Open (no password)", ...

// ---------------------------------------------------------------- Contact
struct Card {
    std::string first, last, company;
    std::string mobile, home, work;
    std::string email;
    std::string address;   // may contain newlines
    int birthday = 0;      // packed yyyymmdd; year 0 = unknown year
    std::string notes;     // title, website, note
    bool empty() const;
};
bool parseVCard(const std::string& text, Card& out);    // the first BEGIN:VCARD ... END:VCARD
bool parseMeCard(const std::string& text, Card& out);   // MECARD:N:Last,First;TEL:...;;
bool parseContact(const std::string& text, Card& out);  // either
std::string cardName(const Card& c);                     // "First Last", or the company

// ------------------------------------------------------------------ Event
struct EventInfo {
    std::string title;
    std::string notes;      // location, description, anything Folio can't keep
    int date = 0;           // packed, local
    bool allDay = false;
    int start = 9 * 60;     // minutes after midnight, local
    int end = 10 * 60;      // same day; never before start
    int repeat = 0;         // as events::Repeat: 0 none, 1 daily, 2 weekly, 3 monthly, 4 yearly
    bool utc = false;       // times were in UTC and were moved to local time
    bool zoned = false;     // a TZID the 3DS can't look up: times kept as written
};
// The first VEVENT (iCalendar or vCalendar 1.0). UTC times ("...Z") are moved
// into local time with utcOffsetMinutes (minutes east of UTC, daylight saving
// included).
bool parseEvent(const std::string& text, int utcOffsetMinutes, EventInfo& out);

// ------------------------------------------------------------------- Link
// http(s) links (one line, no spaces) and MEBKM:TITLE:...;URL:...;; bookmarks.
struct Link {
    std::string url;
    std::string title;   // MEBKM only
};
bool parseLink(const std::string& text, Link& out);

// --------------------------------------------- Google Authenticator export
// otpauth-migration://offline?data=<base64 protobuf>: one QR code can hold
// several accounts (a long export is split over several codes: batchSize >
// 1). Accounts that can't be used (MD5, no secret) are counted in `skipped`.
struct Migration {
    std::vector<otp::Account> accounts;
    int batchIndex = 0, batchSize = 1;
    int skipped = 0;
};
constexpr size_t kMaxMigrationAccounts = 100;
bool parseMigration(const std::string& uri, Migration& out, std::string& error);

// Helpers shared with the tests.
bool base64Decode(const std::string& in, std::string& out);   // standard or URL-safe, padding optional
bool validUtf8(const std::string& s);
std::string latin1ToUtf8(const std::string& s);

} // namespace qr
