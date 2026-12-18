// Host-side unit tests for Wi-Fi transfer's pure logic. Run: tools/test.sh
#include "apps/TransferMath.hpp"
#include "apps/DataStores.hpp"

#include <cstdio>
#include <cstring>

using namespace web;
int fails = 0;

void expect(const char* what, const std::string& got, const std::string& want)
{
    if (got == want) return;
    fails++;
    printf("FAIL %s:\n  got  \"%s\"\n  want \"%s\"\n", what, got.c_str(), want.c_str());
}

void expectTrue(const char* what, bool ok)
{
    if (ok) return;
    fails++;
    printf("FAIL %s\n", what);
}

void testParse()
{
    Request r;
    expectTrue("incomplete head", parseRequest("GET / HTTP/1.1\r\nHost: x\r\n", 65536, r) == Parse::Incomplete);
    expectTrue("simple get", parseRequest("GET /notes?id=3&x=a%20b HTTP/1.1\r\nHost: 10.0.0.2\r\nCookie: a=1; folio=abc\r\n\r\n",
                                          65536, r) == Parse::Done);
    expect("method", r.method, "GET");
    expect("path", r.path, "/notes");
    expect("query", r.query, "id=3&x=a%20b");
    expect("host header", r.header("host"), "10.0.0.2");
    expect("cookie", cookieValue(r.header("cookie"), "folio"), "abc");
    expect("cookie a", cookieValue(r.header("cookie"), "a"), "1");
    expect("cookie missing", cookieValue(r.header("cookie"), "fol"), "");
    expect("decoded path", (parseRequest("GET /a%2Fb+c HTTP/1.0\r\n\r\n", 100, r), r.path), "/a/b+c");

    const std::string post = "POST /new-note HTTP/1.1\r\nContent-Length: 11\r\nContent-Type: x\r\n\r\ntitle=Hello";
    expectTrue("body waits", parseRequest(post.substr(0, post.size() - 3), 65536, r) == Parse::Incomplete);
    expectTrue("body done", parseRequest(post, 65536, r) == Parse::Done);
    expect("body", r.body, "title=Hello");
    expectTrue("too large body", parseRequest("POST / HTTP/1.1\r\nContent-Length: 99999\r\n\r\n", 65536, r) == Parse::TooLarge);
    expectTrue("too large head", parseRequest(std::string(70000, 'a'), 65536, r) == Parse::TooLarge);
    expectTrue("bad cl", parseRequest("POST / HTTP/1.1\r\nContent-Length: -1\r\n\r\n", 65536, r) == Parse::Bad);
    expectTrue("chunked", parseRequest("POST / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n", 65536, r) == Parse::Bad);
    expectTrue("bad line", parseRequest("GARBAGE\r\n\r\n", 65536, r) == Parse::Bad);
    expectTrue("no slash", parseRequest("GET http://x/ HTTP/1.1\r\n\r\n", 65536, r) == Parse::Bad);
    expectTrue("lower method", parseRequest("get / HTTP/1.1\r\n\r\n", 65536, r) == Parse::Bad);
    expectTrue("bad header", parseRequest("GET / HTTP/1.1\r\nnocolon\r\n\r\n", 65536, r) == Parse::Bad);
}

void testForms()
{
    expect("decode", urlDecode("a+b%20c%2b%e2%9c%93"), "a b c+\xe2\x9c\x93");
    expect("decode bad %", urlDecode("100%+%zz%4"), "100% %zz%4");
    expect("decode no plus", urlDecode("a+b", false), "a+b");
    Form f = parseForm("title=Hi+there&body=Line1%0D%0ALine2&empty=&flag&title=second");
    expect("form title", formValue(f, "title"), "Hi there");
    expect("form body", formValue(f, "body"), "Line1\r\nLine2");
    expect("form empty", formValue(f, "empty"), "");
    expect("form missing", formValue(f, "nope"), "");
    expectTrue("form count", f.size() == 5);
    expectTrue("form empty string", parseForm("").empty());
    // Where a form post came from (a phone browser sent "Origin: null" from Folio's own page).
    const std::string self = httpsOrigin("192.168.1.20", 443);
    expectTrue("self: null origin, same-origin fetch", formFromSelf("null", "same-origin", self));
    expectTrue("self: matching origin", formFromSelf("https://192.168.1.20", "", self));
    expectTrue("self: matching origin, other port",
               formFromSelf("https://192.168.1.20:8443", "", httpsOrigin("192.168.1.20", 8443)));
    expectTrue("self: no headers (old browser)", formFromSelf("", "", self));
    expectTrue("self: typed or bookmarked", formFromSelf("", "none", self));
    expectTrue("other: cross-site fetch", !formFromSelf("null", "cross-site", self));
    expectTrue("other: same-site but other port", !formFromSelf("https://192.168.1.20:8000", "same-site", self));
    expectTrue("other: plain http origin", !formFromSelf("http://192.168.1.20", "", self));
    expectTrue("other: port left on 8443", !formFromSelf("https://192.168.1.20", "", httpsOrigin("192.168.1.20", 8443)));
    expectTrue("other: foreign origin", !formFromSelf("https://evil.example", "", self));
    expectTrue("other: null origin alone", !formFromSelf("null", "", self));
}

void testText()
{
    expect("escape", htmlEscape("<a href=\"x\">Tom & Jerry's</a>"),
           "&lt;a href=&quot;x&quot;&gt;Tom &amp; Jerry&#39;s&lt;/a&gt;");
    expect("lines", htmlLines("a<b\nc"), "a&lt;b<br>\nc");
    expect("clean crlf", cleanText("  Line1\r\nLine2\rLine3\n\n ", 100, true), "Line1\nLine2\nLine3");
    expect("clean single", cleanText("a\r\nb\tc", 100, false), "a b c");
    expect("clean controls", cleanText("a\x01\x1b[0mb\x7f", 100, true), "a[0mb");
    expect("clean bad utf8", cleanText("ok\xff\xc3(\xe2\x9c\x93", 100, true), "ok(\xe2\x9c\x93");
    expect("clean overlong", cleanText("\xc0\xaf!", 100, true), "!");
    expect("clean cut", cleanText("ab\xe2\x9c\x93", 4, true), "ab");
    expect("clean cut exact", cleanText("ab\xe2\x9c\x93", 5, true), "ab\xe2\x9c\x93");
    expectTrue("same", sameSecret("abc", "abc") && !sameSecret("abc", "abd") && !sameSecret("abc", "ab"));
    expectTrue("code", isPairCode("012345") && !isPairCode("12345") && !isPairCode("12345a") && !isPairCode("1234567"));
}

void testThrottle()
{
    PairThrottle t;
    for (int i = 0; i < 4; i++) t.fail(1000);
    expectTrue("4 free", t.secondsLeft(1000) == 0);
    t.fail(1000);
    expectTrue("5th blocks 30s", t.secondsLeft(1000) == 30);
    expectTrue("expires", t.secondsLeft(31000) == 0);
    t.fail(31000);
    expectTrue("doubles", t.secondsLeft(31000) == 60);
    for (int i = 0; i < 20; i++) t.fail(0);
    expectTrue("capped at an hour", t.secondsLeft(0) == 3600);
    t.succeed();
    expectTrue("reset", t.secondsLeft(0) == 0 && t.failures() == 0);
}

void testPairing()
{
    std::string code;
    Request r;
    expect("pair url", pairUrl("192.168.1.20", 443, "482913"), "https://192.168.1.20/pair?code=482913");
    expect("pair url port", pairUrl("10.0.0.5", 8443, "000123"), "https://10.0.0.5:8443/pair?code=000123");
    // The QR's address, as the browser asks for it.
    expectTrue("qr get parses", parseRequest("GET /pair?code=482913 HTTP/1.1\r\nHost: 192.168.1.20\r\n\r\n", 65536, r) == Parse::Done);
    expectTrue("qr get is pairing", pairRequest(r, code));
    expect("qr get code", code, "482913");
    expectTrue("host ok", hostMatches(r.header("host"), "192.168.1.20", 443));
    expectTrue("form post parses", parseRequest("POST /pair HTTP/1.1\r\nHost: x\r\nContent-Length: 11\r\n\r\ncode=111222", 65536, r) == Parse::Done);
    expectTrue("form post is pairing", pairRequest(r, code) && code == "111222");
    parseRequest("GET /pair HTTP/1.1\r\nHost: x\r\n\r\n", 65536, r);
    expectTrue("plain /pair visit isn't an attempt", !pairRequest(r, code));
    parseRequest("GET /pair?code= HTTP/1.1\r\nHost: x\r\n\r\n", 65536, r);
    expectTrue("empty code is an attempt", pairRequest(r, code) && code.empty());
    parseRequest("GET /notes?code=482913 HTTP/1.1\r\nHost: x\r\n\r\n", 65536, r);
    expectTrue("other paths aren't pairing", !pairRequest(r, code));
    parseRequest("PUT /pair?code=482913 HTTP/1.1\r\nHost: x\r\n\r\n", 65536, r);
    expectTrue("other methods aren't pairing", !pairRequest(r, code));

    PairThrottle t;
    expectTrue("right code pairs", checkPair("482913", "482913", t, 0) == PairCheck::Paired);
    expectTrue("wrong code", checkPair("482914", "482913", t, 0) == PairCheck::Wrong && t.failures() == 1);
    expectTrue("junk is wrong", checkPair("48291x", "482913", t, 0) == PairCheck::Wrong);
    expectTrue("empty is wrong", checkPair("", "482913", t, 0) == PairCheck::Wrong);
    expectTrue("no code set never pairs", checkPair("", "", t, 0) == PairCheck::Wrong);
    t.fail(0);   // the fifth miss blocks
    expectTrue("throttled even with the right code", checkPair("482913", "482913", t, 1000) == PairCheck::Wait);
    expectTrue("after the wait", checkPair("482913", "482913", t, 31000) == PairCheck::Paired && t.failures() == 0);
    expect("cookie", sessionCookie("folio", "abc"), "folio=abc; Path=/; Secure; HttpOnly; SameSite=Strict");
}

void testIcs()
{
    std::vector<Event> evs(3);
    evs[0].id = 1; evs[0].title = "Lunch, with Sam; ok"; evs[0].date = 20261216; evs[0].start = 12 * 60 + 30; evs[0].end = 13 * 60 + 30;
    evs[0].notes = "Bring\nbook";
    evs[1].id = 2; evs[1].title = "Holiday"; evs[1].date = 20261231; evs[1].allDay = true; evs[1].repeat = events::Yearly;
    evs[2].id = 3; evs[2].title = "Late"; evs[2].date = 20261231; evs[2].start = 23 * 60 + 30; evs[2].end = 0;
    const std::string ics = icsText(evs, "20261217T120000Z");
    const char* want =
        "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nPRODID:-//Folio//Folio for 3DS//EN\r\nCALSCALE:GREGORIAN\r\n"
        "BEGIN:VEVENT\r\nUID:folio-event-1@folio\r\nDTSTAMP:20261217T120000Z\r\n"
        "DTSTART:20261216T123000\r\nDTEND:20261216T133000\r\n"
        "SUMMARY:Lunch\\, with Sam\\; ok\r\nDESCRIPTION:Bring\\nbook\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nUID:folio-event-2@folio\r\nDTSTAMP:20261217T120000Z\r\n"
        "DTSTART;VALUE=DATE:20261231\r\nDTEND;VALUE=DATE:20270101\r\nRRULE:FREQ=YEARLY\r\n"
        "SUMMARY:Holiday\r\nEND:VEVENT\r\n"
        "BEGIN:VEVENT\r\nUID:folio-event-3@folio\r\nDTSTAMP:20261217T120000Z\r\n"
        "DTSTART:20261231T233000\r\nDTEND:20270101T003000\r\n"
        "SUMMARY:Late\r\nEND:VEVENT\r\n"
        "END:VCALENDAR\r\n";
    expect("ics", ics, want);

    // Folding: 75-byte lines, continuation lines start with a space, characters kept whole.
    std::string longLine = "SUMMARY:";
    for (int i = 0; i < 40; i++) longLine += "\xc3\xa9";   // é, 2 bytes each
    const std::string folded = icsFold(longLine);
    size_t start = 0;
    bool ok = true;
    std::string joined;
    while (start < folded.size()) {
        size_t e = folded.find("\r\n", start);
        const std::string part = folded.substr(start, e - start);
        if (part.size() > 75) ok = false;
        joined += start == 0 ? part : part.substr(1);
        if (start != 0 && part[0] != ' ') ok = false;
        if (!part.empty() && ((unsigned char)part.back() == 0xc3)) ok = false;   // split character
        start = e + 2;
    }
    expectTrue("fold widths", ok);
    expect("fold joins back", joined, longLine);
}

void testTar()
{
    unsigned char h[512];
    tarHeader(h, "folio/todos.json", 1234, 1700000000);
    expect("tar name", std::string((char*)h), "folio/todos.json");
    expect("tar size", std::string((char*)h + 124, 11), "00000002322");
    expect("tar magic", std::string((char*)h + 257), "ustar");
    unsigned sum = 0;
    for (int i = 0; i < 512; i++) sum += (i >= 148 && i < 156) ? ' ' : h[i];
    char b[8];
    snprintf(b, sizeof b, "%06o", sum);
    expect("tar checksum", std::string((char*)h + 148, 6), b);
    expectTrue("tar checksum end", h[154] == 0 && h[155] == ' ');
    expectTrue("padding", tarPadding(0) == 0 && tarPadding(1) == 511 && tarPadding(512) == 0 && tarPadding(513) == 511);
    expectTrue("tar size total", tarSize({1234, 0}) == 1024 + 512 + 1536 + 512);
}

void testHttps()
{
    expect("origin 443", httpsOrigin("10.0.0.2", 443), "https://10.0.0.2");
    expect("origin 8443", httpsOrigin("10.0.0.2", 8443), "https://10.0.0.2:8443");
    expect("url", httpsUrl("10.0.0.2", 443), "https://10.0.0.2/");
    expectTrue("host plain", hostMatches("10.0.0.2", "10.0.0.2", 443));
    expectTrue("host :443", hostMatches("10.0.0.2:443", "10.0.0.2", 443));
    expectTrue("host :8443", hostMatches("10.0.0.2:8443", "10.0.0.2", 8443));
    expectTrue("host other port", !hostMatches("10.0.0.2:80", "10.0.0.2", 443));
    expectTrue("host other name", !hostMatches("evil.example", "10.0.0.2", 443));
    expectTrue("host prefix", !hostMatches("10.0.0.21", "10.0.0.2", 443));

    expect("redirect waits", httpsRedirect("GET /notes HTTP/1.1", "10.0.0.2", 443), "");
    const std::string r = httpsRedirect("GET /notes?id=3 HTTP/1.1\r\nHost: 10.0.0.2\r\n", "10.0.0.2", 443);
    expectTrue("redirect status", r.compare(0, 20, "HTTP/1.1 302 Found\r\n") == 0);
    expectTrue("redirect location", r.find("\r\nLocation: https://10.0.0.2/notes?id=3\r\n") != std::string::npos);
    expectTrue("redirect ends head", r.find("\r\n\r\n") != std::string::npos);
    const std::string r2 = httpsRedirect("GET / HTTP/1.1\r\n", "10.0.0.2", 8443);
    expectTrue("redirect 8443", r2.find("Location: https://10.0.0.2:8443/\r\n") != std::string::npos);
    const std::string r3 = httpsRedirect("GET //evil.example/x HTTP/1.1\r\n", "10.0.0.2", 443);
    expectTrue("redirect no other host", r3.find("Location: https://10.0.0.2/\r\n") != std::string::npos);
    const std::string r4 = httpsRedirect("GET /a\"<b HTTP/1.1\r\n", "10.0.0.2", 443);
    expectTrue("redirect odd path", r4.find("Location: https://10.0.0.2/\r\n") != std::string::npos);
    const std::string r5 = httpsRedirect(std::string(5000, 'x'), "10.0.0.2", 443);
    expectTrue("redirect garbage", r5.find("Location: https://10.0.0.2/\r\n") != std::string::npos);
    const std::string r6 = httpsRedirect("GET /\x01x HTTP/1.1\r\n", "10.0.0.2", 443);
    expectTrue("redirect control char", r6.find("Location: https://10.0.0.2/\r\n") != std::string::npos);

    const std::vector<uint8_t> san = subjectAltNameIp("192.168.1.20");
    expectTrue("san ip", san == std::vector<uint8_t>({0x30, 0x06, 0x87, 0x04, 192, 168, 1, 20}));
    expectTrue("san bad", subjectAltNameIp("192.168.1").empty() && subjectAltNameIp("1.2.3.256").empty() &&
                              subjectAltNameIp("1.2.3.4x").empty() && subjectAltNameIp("").empty());
    const uint8_t h[10] = {0xAB, 0x01, 0xCD, 0x23, 0xEF, 0x45, 0x67, 0x89, 0x10, 0xff};
    expect("fingerprint", fingerprintText(h, 8), "AB 01 CD 23  EF 45 67 89");
    expect("x509 epoch", x509Time(0), "19700101000000");
    expect("x509 time", x509Time(1797379199), "20261215235959");
    expect("x509 leap", x509Time(951782400), "20000229000000");
    expect("fingerprint 2", fingerprintText(h, 2), "AB 01");
}

int main()
{
    testHttps();
    testParse();
    testForms();
    testText();
    testThrottle();
    testPairing();
    testIcs();
    testTar();
    if (fails) {
        printf("transfer: %d failure(s)\n", fails);
        return 1;
    }
    printf("transfer: all tests passed\n");
    return 0;
}
