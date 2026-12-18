#pragma once
// Pure logic for Wi-Fi transfer (no 3DS APIs; unit-tested on the PC in
// tests/transfer_test.cpp): reading HTTP requests, form and cookie parsing,
// HTML escaping, cleaning text typed in a browser, the pairing-code
// throttle, an iCalendar exporter and tar headers for the backup download.

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

struct Event;

namespace web {

// ------------------------------------------------------------------ HTTP
struct Request {
    std::string method;    // "GET", "POST"
    std::string path;      // "/notes" (percent-decoded, no query)
    std::string query;     // raw text after '?', "" if none
    std::vector<std::pair<std::string, std::string>> headers;   // names lowercased
    std::string body;

    // Value of a header (name in lowercase), "" if absent.
    std::string header(const char* name) const;
};

enum class Parse { Incomplete, Done, Bad, TooLarge };

// The request line and headers only (the body need not be there yet).
// Done: `bodyStart` is where the body starts in `buf` and `bodyLength` its
// declared length (Content-Length, 0 if none). TooLarge: the head passes
// `maxHead`, or the length can't be a number Folio would take.
Parse parseHead(const std::string& buf, size_t maxHead, Request& out, size_t& bodyStart, size_t& bodyLength);

// Parses one request from the bytes received so far. Incomplete: wait for
// more. TooLarge: the head or the declared body would pass `maxBytes`.
// Chunked uploads aren't supported (Bad); browsers send Content-Length.
Parse parseRequest(const std::string& buf, size_t maxBytes, Request& out);

const char* statusText(int code);   // 200 -> "OK"

// ------------------------------------------------------------ forms/text
using Form = std::vector<std::pair<std::string, std::string>>;

// Percent-decoding; '+' is a space when `plusIsSpace` (form bodies, queries).
std::string urlDecode(const std::string& s, bool plusIsSpace = true);
// application/x-www-form-urlencoded (or a query string), in order.
Form parseForm(const std::string& s);
// First value for `key`, or "" if there is none.
std::string formValue(const Form& form, const char* key);

// The value of cookie `name` in a Cookie header, "" if absent.
std::string cookieValue(const std::string& cookieHeader, const char* name);

// & < > " ' escaped, for text and attribute values alike.
std::string htmlEscape(const std::string& s);
// Like htmlEscape, with line breaks as <br>.
std::string htmlLines(const std::string& s);

// Text typed in a browser, made fit to store: CRLF and CR become LF (or a
// space when !multiline), other control characters and invalid UTF-8 are
// dropped, surrounding blanks trimmed, and the result cut to at most
// `maxBytes` without splitting a character.
std::string cleanText(const std::string& s, size_t maxBytes, bool multiline);

// Both strings the same, timing independent of where they differ.
bool sameSecret(const std::string& a, const std::string& b);

// Six digits exactly.
bool isPairCode(const std::string& s);

// Whether a form post came from Folio's own pages. The browser's
// Sec-Fetch-Site says so directly when it sends one; otherwise the Origin
// must be `self` (see httpsOrigin). Some browsers send "Origin: null" for
// their own pages, so "null" is only trusted together with Sec-Fetch-Site.
bool formFromSelf(const std::string& origin, const std::string& secFetchSite, const std::string& self);

// ----------------------------------------------------------------- HTTPS
// The site's origin as a browser names it: "https://192.168.1.20" on 443
// (the default port is left out), "https://192.168.1.20:8443" otherwise.
std::string httpsOrigin(const std::string& ip, int port);
// The address shown on the 3DS: the origin and "/".
inline std::string httpsUrl(const std::string& ip, int port) { return httpsOrigin(ip, port) + "/"; }
// Whether a Host header names this server: the IP, or the IP with its port
// (":443" too, which browsers leave out but other clients may send).
bool hostMatches(const std::string& hostHeader, const std::string& ip, int port);

// The whole reply of the plain-HTTP port: a redirect to the same path on
// the HTTPS address. `head` is what the browser sent so far; "" while the
// request line isn't complete yet (after 4 KB it answers anyway, with "/").
// Odd paths are replaced by "/" (only printable ASCII is passed on).
std::string httpsRedirect(const std::string& head, const std::string& ip, int httpsPort);

// A certificate's subjectAltName extension value (DER) naming one IPv4
// address: SEQUENCE { [7] OCTET STRING (4 bytes) }. Empty if `ip` isn't one.
std::vector<uint8_t> subjectAltNameIp(const std::string& ip);
// The first `bytes` bytes of a fingerprint in uppercase hex, in pairs
// separated by spaces and groups of four by two spaces: "AB 12 CD 34  EF ..."
// Chrome shows SHA-256 fingerprints with spaces, Firefox with colons.
std::string fingerprintText(const uint8_t* hash, size_t bytes);
// A certificate validity time, "YYYYMMDDhhmmss" (UTC), as mbedtls takes it.
std::string x509Time(int64_t unixSeconds);

// --------------------------------------------------------- pairing throttle
// Wrong pairing codes: the first four are free, then each miss blocks
// guessing for 30 s, doubling every time (up to an hour). A right code resets it.
class PairThrottle {
public:
    int secondsLeft(uint64_t nowMs) const;   // > 0 while guesses are refused
    void fail(uint64_t nowMs);
    void succeed() { failures_ = 0; until_ = 0; }
    int failures() const { return failures_; }

private:
    int failures_ = 0;
    uint64_t until_ = 0;
};

// ---------------------------------------------------------------- pairing
// A browser pairs by typing the code into the form (POST /pair, code=...) or
// by opening the address in the Transfer screen's QR code (GET
// /pair?code=...). pairRequest says whether req is one of those and gives the
// code it offers; checkPair decides, throttling wrong codes the same way for
// both.
bool pairRequest(const Request& req, std::string& code);
enum class PairCheck { Paired, Wait, Wrong };
PairCheck checkPair(const std::string& offered, const std::string& code, PairThrottle& throttle, uint64_t nowMs);
// The QR code's address: https://<ip>[:port]/pair?code=<code>.
std::string pairUrl(const std::string& ip, int port, const std::string& code);
// The session cookie set on pairing.
std::string sessionCookie(const char* name, const std::string& token);

// ---------------------------------------------------------------- uploads
// Requests are capped at transfer::kMaxRequest (64 KB). The one route that
// takes files (import) may send up to kMaxUpload, but only once the site
// has seen its head and agreed (signed in, from the site's own page: see
// TransferSite::admitUpload); admitsUpload is the part of that check that
// needs no session.
constexpr const char* kUploadPath = "/import";
constexpr size_t kMaxUpload = 4 * 1024 * 1024;
bool admitsUpload(const Request& head, size_t bodyLength);

// multipart/form-data (RFC 7578), as browsers send a form with a file. Parts
// point into `body` (offset, length) so a big file isn't copied. False if
// the body isn't well formed. At most 32 parts.
struct Part {
    std::string name, filename, contentType;
    bool isFile = false;       // had a filename parameter (maybe "": no file picked)
    size_t offset = 0, length = 0;
};
bool parseMultipart(const std::string& contentType, const std::string& body, std::vector<Part>& out);
const Part* findPart(const std::vector<Part>& parts, const char* name);

// A safe file name for Content-Disposition: letters, digits and a few marks
// of `title` (other runs become '-', cut to 60 bytes), or `fallback`; then `ext`.
std::string downloadName(const std::string& title, const char* fallback, const char* ext);

// `text` HTML-escaped, with each ASCII-case-insensitive match of `query` in <mark>.
std::string highlight(const std::string& text, const std::string& query);

// ------------------------------------------------------------- iCalendar
// Events as an iCalendar (RFC 5545) file: floating local times, all-day
// events as dates, repeats as RRULEs, text escaped and lines folded at 75
// bytes, CRLF line ends. `stamp` is the DTSTAMP ("20261217T120000Z").
std::string icsText(const std::vector<Event>& events, const std::string& stamp);
std::string icsEscape(const std::string& s);
std::string icsFold(const std::string& line);   // with the CRLF

// -------------------------------------------------------------------- tar
// A POSIX ustar header for a regular file. `name` must be under 100 bytes.
void tarHeader(unsigned char out[512], const std::string& name, uint64_t size, int64_t mtime);
inline uint64_t tarPadding(uint64_t size) { return (512 - size % 512) % 512; }
// Bytes a tar of files with these sizes takes, end marker included.
uint64_t tarSize(const std::vector<uint64_t>& sizes);

} // namespace web
