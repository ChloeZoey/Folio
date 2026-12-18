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
    expectTrue("self: null origin, same-origin fetch", formFromSelf("null", "same-origin", "192.168.1.20"));
    expectTrue("self: matching origin", formFromSelf("http://192.168.1.20", "", "192.168.1.20"));
    expectTrue("self: no headers (old browser)", formFromSelf("", "", "192.168.1.20"));
    expectTrue("self: typed or bookmarked", formFromSelf("", "none", "192.168.1.20"));
    expectTrue("other: cross-site fetch", !formFromSelf("null", "cross-site", "192.168.1.20"));
    expectTrue("other: same-site but other port", !formFromSelf("http://192.168.1.20:8000", "same-site", "192.168.1.20"));
    expectTrue("other: foreign origin", !formFromSelf("http://evil.example", "", "192.168.1.20"));
    expectTrue("other: null origin alone", !formFromSelf("null", "", "192.168.1.20"));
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

int main()
{
    testParse();
    testForms();
    testText();
    testThrottle();
    testIcs();
    testTar();
    if (fails) {
        printf("transfer: %d failure(s)\n", fails);
        return 1;
    }
    printf("transfer: all tests passed\n");
    return 0;
}
