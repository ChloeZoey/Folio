// Host-side tests for Wi-Fi Transfer's import (contacts and calendar files
// as phones and calendar apps export them), its upload plumbing (request
// heads, multipart forms) and the scribble PNG. Run: tools/test.sh
#include "apps/TransferImage.hpp"
#include "apps/TransferImport.hpp"
#include "apps/TransferMath.hpp"

#include <cstdio>
#include <cstring>
#include <string>

int fails = 0;

void expect(const char* what, const std::string& got, const std::string& want)
{
    if (got == want) return;
    fails++;
    printf("FAIL %s:\n  got  \"%s\"\n  want \"%s\"\n", what, got.c_str(), want.c_str());
}

void expectInt(const char* what, long long got, long long want)
{
    if (got == want) return;
    fails++;
    printf("FAIL %s: got %lld, want %lld\n", what, got, want);
}

void expectTrue(const char* what, bool ok)
{
    if (ok) return;
    fails++;
    printf("FAIL %s\n", what);
}

std::string crlf(const std::string& s)
{
    std::string o;
    for (char c : s) {
        if (c == '\n') o += "\r\n";
        else o += c;
    }
    return o;
}

// A base64-looking picture, folded the vCard 3.0 way (75-byte lines, a space in front).
std::string photo30(size_t bytes)
{
    std::string o = "PHOTO;ENCODING=b;TYPE=JPEG:";
    size_t line = o.size();
    for (size_t i = 0; i < bytes; i++) {
        if (line >= 75) { o += "\n "; line = 1; }
        o += "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"[i % 64];
        line++;
    }
    return o + "\n";
}

// vCard 2.1 as Android writes it: base64 lines indented by two spaces, then a blank line.
std::string photo21(int lines)
{
    std::string o = "PHOTO;ENCODING=BASE64;JPEG:/9j/4AAQSkZJRgABAQAAAQABAAD\n";
    for (int i = 0; i < lines; i++) o += "  QUJDREVGR0hJSktMTU5PUFFSU1RVVldYWVphYmNkZWZnaGlqa2xtbm9wcXJzdHV2d3h5\n";
    return o + "\n";
}

void testContacts()
{
    // A phone's whole address book: vCard 3.0 with photos, groups and folding.
    std::string vcf;
    for (int i = 0; i < 600; i++) {
        vcf += "BEGIN:VCARD\nVERSION:3.0\n";
        vcf += "N:Person" + std::to_string(i) + ";Test;;;\nFN:Test Person" + std::to_string(i) + "\n";
        vcf += "item1.TEL;TYPE=CELL:+1 555 01" + std::to_string(1000 + i) + "\nitem1.X-ABLabel:mobile\n";
        if (i % 3 == 0) vcf += photo30(3000);
        vcf += "EMAIL;TYPE=INTERNET:person" + std::to_string(i) + "@example.com\n";
        vcf += "NOTE:A long note that the exporter folded over two lines because it went past seventy-f\n ive bytes\n";
        vcf += "END:VCARD\n";
    }
    const importer::Result r = importer::parse(crlf(vcf), 0);
    expectTrue("recognized", r.recognized);
    expectInt("600 contacts", (long long)r.entries.size(), 600);
    expectInt("photos dropped", r.binaryDropped, 200);
    expectInt("none skipped", r.skipped, 0);
    if (r.entries.size() == 600) {
        const Contact& c = r.entries[3].contact;   // one with a photo
        expect("first", c.first, "Test");
        expect("last", c.last, "Person3");
        expect("mobile", c.mobile, "+1 555 011003");
        expect("email", c.email, "person3@example.com");
        expectTrue("folded note joined", c.notes.find("seventy-five bytes") != std::string::npos);
        expectTrue("no base64 in notes", c.notes.find("ABCDEFG") == std::string::npos);
        expect("title", importer::title(r.entries[0]), "Test Person0");
    }

    // vCard 2.1 (Android, Palm): quoted-printable with soft breaks, an indented
    // photo ended by a blank line, LF line ends; a UTF-8 BOM in front.
    const std::string v21 = "\xEF\xBB\xBF"
                            "BEGIN:VCARD\nVERSION:2.1\nN;CHARSET=UTF-8;ENCODING=QUOTED-PRINTABLE:M=C3=BCller;J=C3=BCrgen;;;\n"
                            "TEL;CELL:0151 2345678\nTEL;HOME:030 1234567\n" + photo21(40) +
                            "NOTE;ENCODING=QUOTED-PRINTABLE:Line one=0D=0ALine =\ntwo\n"
                            "END:VCARD\n"
                            "BEGIN:VCARD\nVERSION:2.1\nN:Lovelace;Ada\nORG:Analytical Engines\nEND:VCARD\n";
    const importer::Result r2 = importer::parse(v21, 0);
    expectInt("2.1 count", (long long)r2.entries.size(), 2);
    expectInt("2.1 photo", r2.binaryDropped, 1);
    if (r2.entries.size() == 2) {
        const Contact& c = r2.entries[0].contact;
        expect("qp utf-8 name", c.first + " " + c.last, "J\xC3\xBCrgen M\xC3\xBCller");
        expect("cell", c.mobile, "0151 2345678");
        expect("home", c.home, "030 1234567");
        expect("qp note", c.notes, "Line one\nLine two");
        expect("ada company", r2.entries[1].contact.company, "Analytical Engines");
    }

    // vCard 4.0 (FN only, VALUE=uri photo, TEL;VALUE=uri).
    const std::string v40 = "BEGIN:VCARD\r\nVERSION:4.0\r\nFN:Grace Hopper\r\nN:Hopper;Grace;;;\r\n"
                            "PHOTO:data:image/jpeg;base64,/9j/4AAQSkZJRg\r\n"
                            "TEL;VALUE=uri;TYPE=\"voice,home\":tel:+1-555-555-0100\r\nBDAY:--1209\r\nEND:VCARD\r\n";
    const importer::Result r4 = importer::parse(v40, 0);
    expectInt("4.0 count", (long long)r4.entries.size(), 1);
    if (!r4.entries.empty()) {
        expect("4.0 name", importer::title(r4.entries[0]), "Grace Hopper");
        expectTrue("4.0 has a phone", !r4.entries[0].contact.home.empty() || !r4.entries[0].contact.mobile.empty());
        expectInt("4.0 birthday", r4.entries[0].contact.birthday, 1209);
    }

    // A card that never ends, and junk: no crash, the good one is read.
    const importer::Result rb = importer::parse("BEGIN:VCARD\nN:Good;One\nEND:VCARD\nBEGIN:VCARD\nN:Cut;Off\n", 0);
    expectInt("cut-off count", (long long)rb.entries.size(), 1);
    expectInt("cut-off skipped", rb.skipped, 1);
    const importer::Result rj = importer::parse("hello, this is just text\nnot a card\n", 0);
    expectTrue("plain text not recognized", !rj.recognized && rj.entries.empty());
    // A range of a bigger buffer (a multipart body).
    const std::string around = "xxxxBEGIN:VCARD\nN:In;Range\nEND:VCARD\nyyyy";
    const importer::Result rr = importer::parse(around, 4, around.size() - 8, 0);
    expectInt("range", (long long)rr.entries.size(), 1);
}

void testCalendar()
{
    // iCalendar as Google/Apple export it: a VTIMEZONE, events with UTC and
    // local times, an all-day one, a repeat, a reminder (VALARM, whose own
    // DESCRIPTION mustn't become the event's), a to-do, folding.
    const std::string ics =
        "BEGIN:VCALENDAR\nVERSION:2.0\nPRODID:-//Google Inc//Google Calendar 70.9054//EN\n"
        "BEGIN:VTIMEZONE\nTZID:America/Chicago\nBEGIN:STANDARD\nDTSTART:19701101T020000\nTZOFFSETTO:-0600\nEND:STANDARD\n"
        "END:VTIMEZONE\n"
        "BEGIN:VEVENT\nDTSTART:20261218T150000Z\nDTEND:20261218T160000Z\nSUMMARY:Dentist\nLOCATION:Main St\n"
        "BEGIN:VALARM\nACTION:DISPLAY\nDESCRIPTION:This is an event reminder\nTRIGGER:-P0DT0H30M0S\nEND:VALARM\n"
        "END:VEVENT\n"
        "BEGIN:VEVENT\nDTSTART;VALUE=DATE:20261225\nDTEND;VALUE=DATE:20261226\nSUMMARY:Christmas\nRRULE:FREQ=YEARLY\n"
        "END:VEVENT\n"
        "BEGIN:VEVENT\nDTSTART;TZID=America/Chicago:20270104T090000\nDTEND;TZID=America/Chicago:20270104T093000\n"
        "SUMMARY:Stand-up meeting with a title long enough that it gets folded by the e\n xporter\nEND:VEVENT\n"
        "BEGIN:VTODO\nSUMMARY:Buy stamps\nDUE;VALUE=DATE:20261220\nPRIORITY:1\nEND:VTODO\n"
        "END:VCALENDAR\n";
    const importer::Result r = importer::parse(crlf(ics), -360);   // US Central
    expectInt("calendar count", (long long)r.entries.size(), 4);
    if (r.entries.size() == 4) {
        const Event& d = r.entries[0].event;
        expect("dentist", d.title, "Dentist");
        expectInt("utc to local", d.start, 9 * 60);
        expectInt("utc end", d.end, 10 * 60);
        expectTrue("alarm text left out", d.notes.find("reminder") == std::string::npos);
        expectTrue("location kept", d.notes.find("Main St") != std::string::npos);
        const Event& x = r.entries[1].event;
        expectTrue("all day", x.allDay);
        expectInt("yearly", x.repeat, events::Yearly);
        expectInt("xmas date", x.date, 20261225);
        expect("folded title", r.entries[2].event.title,
               "Stand-up meeting with a title long enough that it gets folded by the exporter");
        expectInt("tzid local", r.entries[2].event.start, 9 * 60);
        expectTrue("to-do", r.entries[3].kind == importer::Kind::Task);
        expect("to-do title", r.entries[3].task.title, "Buy stamps");
        expectInt("to-do due", r.entries[3].task.due, 20261220);
    }
    // vCalendar 1.0 (.vcs) as a Palm or old phone writes it.
    const std::string vcs = "BEGIN:VCALENDAR\r\nVERSION:1.0\r\nBEGIN:VEVENT\r\nDTSTART:20261201T083000\r\n"
                            "DTEND:20261201T090000\r\nDESCRIPTION:Breakfast\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n";
    const importer::Result rv = importer::parse(vcs, 0);
    expectInt("vcs count", (long long)rv.entries.size(), 1);
    if (!rv.entries.empty()) expect("vcs title", rv.entries[0].event.title, "Breakfast");

    // Many events.
    std::string big = "BEGIN:VCALENDAR\nVERSION:2.0\n";
    for (int i = 0; i < 2100; i++)
        big += "BEGIN:VEVENT\nDTSTART:20270101T100000\nSUMMARY:Event " + std::to_string(i) + "\nEND:VEVENT\n";
    big += "END:VCALENDAR\n";
    const importer::Result rbig = importer::parse(big, 0);
    expectInt("capped", (long long)rbig.entries.size(), (long long)importer::kMaxEntries);
    expectTrue("truncated", rbig.truncated);
}

void testDuplicates()
{
    std::vector<Contact> mine(2);
    mine[0].first = "Ada";
    mine[0].last = "Lovelace";
    mine[0].mobile = "(555) 010-2000";
    mine[1].first = "Name";
    mine[1].last = "Only";
    std::vector<Event> myEvents(1);
    myEvents[0].title = "Dentist";
    myEvents[0].date = 20261218;
    myEvents[0].start = 9 * 60;
    std::vector<Task> myTasks(1);
    myTasks[0].title = "Buy stamps";
    myTasks[0].due = 20261220;

    const std::string text =
        "BEGIN:VCARD\nN:Lovelace;Ada\nTEL;CELL:+1 555 010 2000\nEND:VCARD\n"     // same number, with a country code
        "BEGIN:VCARD\nN:Lovelace;Ada\nTEL;CELL:555 999 1234\nEND:VCARD\n"        // another Ada: new
        "BEGIN:VCARD\nN:Only;Name\nEND:VCARD\n"                                   // name only, both: duplicate
        "BEGIN:VCARD\nN:Babbage;Charles\nEMAIL:cb@example.com\nEND:VCARD\n"
        "BEGIN:VCARD\nN:Babbage;Charles\nEMAIL:CB@Example.com\nEND:VCARD\n"       // twice in the file
        "BEGIN:VEVENT\nDTSTART:20261218T090000\nSUMMARY:dentist\nEND:VEVENT\n"    // same title, day, time
        "BEGIN:VEVENT\nDTSTART:20261218T110000\nSUMMARY:Dentist\nEND:VEVENT\n"    // another time: new
        "BEGIN:VTODO\nSUMMARY:Buy stamps\nDUE:20261220\nEND:VTODO\n";
    importer::Result r = importer::parse(text, 0);
    expectInt("dup input", (long long)r.entries.size(), 8);
    importer::markDuplicates(r.entries, mine, myEvents, myTasks);
    const importer::Dup want[] = {importer::Dup::InFolio, importer::Dup::None, importer::Dup::InFolio, importer::Dup::None,
                                  importer::Dup::InFile, importer::Dup::InFolio, importer::Dup::None, importer::Dup::InFolio};
    for (size_t i = 0; i < r.entries.size() && i < 8; i++) {
        char what[32];
        snprintf(what, sizeof what, "dup %zu", i);
        expectInt(what, (int)r.entries[i].dup, (int)want[i]);
    }
}

void testUploads()
{
    web::Request r;
    size_t start = 0, len = 0;
    const std::string head = "POST /import HTTP/1.1\r\nHost: 10.0.0.2\r\nContent-Length: 3000000\r\n\r\nabc";
    expectTrue("head done", web::parseHead(head, 65536, r, start, len) == web::Parse::Done);
    expectInt("body start", (long long)start, (long long)head.size() - 3);
    expectInt("body length", (long long)len, 3000000);
    expectTrue("whole request too large", web::parseRequest(head, 65536, r) == web::Parse::TooLarge);
    expectTrue("upload admitted", web::admitsUpload(r, len));
    expectTrue("too big upload", !web::admitsUpload(r, web::kMaxUpload + 1));
    r.path = "/notes/new";
    expectTrue("other paths not", !web::admitsUpload(r, len));
    r.path = "/import";
    r.method = "GET";
    expectTrue("GET not", !web::admitsUpload(r, len));
    expectTrue("head incomplete", web::parseHead("POST /import HTTP/1.1\r\nHost: x\r\n", 65536, r, start, len) ==
                                      web::Parse::Incomplete);

    // A form as Firefox sends it: a file and a (blank) textarea.
    const std::string body = "------geckoformboundary1234\r\n"
                             "Content-Disposition: form-data; name=\"file\"; filename=\"My \\\"contacts\\\".vcf\"\r\n"
                             "Content-Type: text/vcard\r\n\r\n"
                             "BEGIN:VCARD\r\nN:A;B\r\nEND:VCARD\r\n"
                             "\r\n------geckoformboundary1234\r\n"
                             "Content-Disposition: form-data; name=\"text\"\r\n\r\n"
                             "\r\n------geckoformboundary1234--\r\n";
    std::vector<web::Part> parts;
    expectTrue("multipart", web::parseMultipart("multipart/form-data; boundary=----geckoformboundary1234", body, parts));
    expectInt("parts", (long long)parts.size(), 2);
    const web::Part* f = web::findPart(parts, "file");
    expectTrue("file part", f && f->isFile);
    if (f) {
        expect("filename", f->filename, "My \"contacts\".vcf");
        expect("content type", f->contentType, "text/vcard");
        expect("file data", body.substr(f->offset, f->length), "BEGIN:VCARD\r\nN:A;B\r\nEND:VCARD\r\n");
    }
    const web::Part* t = web::findPart(parts, "text");
    expectTrue("text part", t && !t->isFile && t->length == 0);
    expectTrue("quoted boundary", web::parseMultipart("multipart/form-data; boundary=\"----geckoformboundary1234\"", body, parts));
    expectTrue("wrong boundary", !web::parseMultipart("multipart/form-data; boundary=nope", body, parts));
    expectTrue("not multipart", !web::parseMultipart("application/x-www-form-urlencoded", body, parts));
    expectTrue("cut off", !web::parseMultipart("multipart/form-data; boundary=----geckoformboundary1234",
                                               body.substr(0, body.size() / 2), parts));
    // An empty file input: a part with filename="" and nothing in it.
    const std::string none = "--b\r\nContent-Disposition: form-data; name=\"file\"; filename=\"\"\r\n"
                             "Content-Type: application/octet-stream\r\n\r\n\r\n--b--\r\n";
    expectTrue("empty file", web::parseMultipart("multipart/form-data; boundary=b", none, parts) && parts.size() == 1 &&
                                 parts[0].isFile && parts[0].length == 0);

    expect("name plain", web::downloadName("Groceries", "x", ".png"), "Groceries.png");
    expect("name odd", web::downloadName("Dec 16, 9:41 PM", "memo", ".wav"), "Dec 16- 9-41 PM.wav");
    expect("name quotes", web::downloadName("a\"b\r\nc/../d", "x", ".svg"), "a-b-c-.-d.svg");
    expect("name empty", web::downloadName("\xE2\x98\x85\xE2\x98\x85", "scribble", ".svg"), "scribble.svg");
    expect("name dots", web::downloadName("...", "memo", ".wav"), "memo.wav");

    expect("highlight", web::highlight("Buy <milk> and MILKshake", "milk"),
           "Buy &lt;<mark>milk</mark>&gt; and <mark>MILK</mark>shake");
    expect("highlight none", web::highlight("a&b", "zz"), "a&amp;b");
    expect("highlight amp", web::highlight("a&b", "&"), "a<mark>&amp;</mark>b");
}

uint32_t be32(const std::string& s, size_t at)
{
    return (uint32_t)(unsigned char)s[at] << 24 | (uint32_t)(unsigned char)s[at + 1] << 16 |
           (uint32_t)(unsigned char)s[at + 2] << 8 | (unsigned char)s[at + 3];
}

void testPng()
{
    expectInt("crc32 IEND", inkimg::crc32((const uint8_t*)"IEND", 4), 0xAE426082);
    expectInt("crc32 check", inkimg::crc32((const uint8_t*)"123456789", 9), 0xCBF43926);
    expectInt("adler32", inkimg::adler32((const uint8_t*)"Wikipedia", 9), 0x11E60398);
    std::string big(200000, '\xFF');
    expectInt("adler32 long", inkimg::adler32((const uint8_t*)big.data(), big.size()),
              // computed the slow way
              [&] {
                  uint32_t a = 1, b = 0;
                  for (unsigned char c : big) { a = (a + c) % 65521; b = (b + a) % 65521; }
                  return (long long)(b << 16 | a);
              }());

    std::vector<inkimg::Stroke> strokes(2);
    strokes[0].rgb = 0x1E2A36;
    strokes[0].width = 4;
    strokes[0].pts = {{10, 10}, {100, 50}, {300, 190}};
    strokes[1].rgb = 0xE5484D;
    strokes[1].width = 2;
    strokes[1].pts = {{160, 100}};   // a dot
    const std::string png = inkimg::scribblePng(320, 200, 2, 0xFFFDF5, strokes);
    expectTrue("signature", png.compare(0, 8, "\x89PNG\r\n\x1a\n", 8) == 0);
    expect("IHDR", png.substr(12, 4), "IHDR");
    expectInt("width", be32(png, 16), 640);
    expectInt("height", be32(png, 20), 400);
    expectInt("indexed", (unsigned char)png[25], 3);
    expect("ends with IEND", png.substr(png.size() - 8, 4), "IEND");
    // Walk the chunks: each CRC right, and the image data holds every row.
    size_t at = 8, idat = 0;
    bool crcOk = true;
    std::string z;
    while (at + 12 <= png.size()) {
        const uint32_t n = be32(png, at);
        const std::string type = png.substr(at + 4, 4);
        crcOk &= inkimg::crc32((const uint8_t*)png.data() + at + 4, n + 4) == be32(png, at + 8 + n);
        if (type == "IDAT") { idat++; z += png.substr(at + 8, n); }
        if (type == "PLTE") expectInt("palette entries", n / 3, 3);
        at += 12 + n;
    }
    expectTrue("chunk CRCs", crcOk);
    expectInt("one IDAT", (long long)idat, 1);
    // Unpack the stored blocks.
    std::string raw;
    size_t p = 2;
    bool last = false;
    while (!last && p + 5 <= z.size()) {
        last = z[p] & 1;
        const size_t n = (unsigned char)z[p + 1] | (unsigned char)z[p + 2] << 8;
        const size_t nn = (unsigned char)z[p + 3] | (unsigned char)z[p + 4] << 8;
        expectTrue("NLEN", (n ^ 0xFFFF) == nn);
        raw += z.substr(p + 5, n);
        p += 5 + n;
    }
    expectInt("raw size", (long long)raw.size(), 641LL * 400);   // a filter byte and 640 pixels a row
    expectInt("adler at end", be32(z, p), inkimg::adler32((const uint8_t*)raw.data(), raw.size()));
    auto pixel = [&](int x, int y) { return (int)(unsigned char)raw[(size_t)y * 641 + 1 + x]; };
    expectInt("background", pixel(0, 399), 0);
    expectInt("on the line", pixel(20, 20), 1);        // (10,10) at 2x
    expectInt("dot", pixel(320, 200), 2);
    expectInt("beside the dot", pixel(330, 200), 0);
}

int main()
{
    testContacts();
    testCalendar();
    testDuplicates();
    testUploads();
    testPng();
    if (fails) {
        printf("import: %d failure(s)\n", fails);
        return 1;
    }
    printf("import: all tests passed\n");
    return 0;
}
