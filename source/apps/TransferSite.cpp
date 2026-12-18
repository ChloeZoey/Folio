#include "apps/TransferSite.hpp"

#include <3ds.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <memory>
#include <sys/stat.h>

#include "apps/DataStores.hpp"
#include "apps/FindSearch.hpp"
#include "apps/MemoCodec.hpp"
#include "apps/MemoFormat.hpp"
#include "apps/MemoStore.hpp"
#include "apps/TransferImage.hpp"
#include "core/SecureMem.hpp"
#include "apps/ExpenseStore.hpp"
#include "apps/JournalStore.hpp"
#include "apps/ListStore.hpp"
#include "apps/ScribbleScene.hpp"
#include "core/PrivateStore.hpp"
#include "core/Backup.hpp"
#include "core/Clock.hpp"
#include "core/Crypto.hpp"
#include "core/Date.hpp"
#include "core/Settings.hpp"
#include "core/Storage.hpp"

using web::htmlEscape;
using web::htmlLines;

namespace {

constexpr const char* kCookie = "folio";
constexpr int kMaxSessions = 4;
constexpr size_t kMaxLog = 6;
constexpr size_t kNoteMax = 4000;      // as the Notes editor
constexpr size_t kTitleMax = 200;
constexpr size_t kItemMax = 80;        // as the Lists editor
constexpr int kMaxItemsAtOnce = 200;
constexpr int kJournalPage = 30;
constexpr int kAgendaDays = 60;
constexpr size_t kQueryMax = 100;
constexpr size_t kMaxHitsPerKind = 50;

// --------------------------------------------------------------- page frame
const char* kStyle =
    ":root{color-scheme:light dark;--bg:#eef3f8;--card:#fff;--ink:#24303c;--soft:#657789;--line:#d0dce7;"
    "--accent:#9a43c9}"
    "@media(prefers-color-scheme:dark){:root{--bg:#10161d;--card:#2a3643;--ink:#e4ecf3;--soft:#93a4b4;"
    "--line:#3a4858;--accent:#d58bf0}}"
    "body{margin:0;font:16px/1.45 system-ui,-apple-system,'Segoe UI',sans-serif;background:var(--bg);"
    "color:var(--ink)}"
    "header{background:linear-gradient(#d58bf0,#9a43c9);padding:10px 16px}"
    "header a{color:#fff;text-decoration:none;margin-right:14px;font-weight:600;white-space:nowrap}"
    "header form{display:inline}header button{background:none;border:1px solid #fff8;padding:1px 10px}"
    "main{max-width:860px;margin:0 auto;padding:8px 16px 40px}"
    ".card{background:var(--card);border-radius:12px;padding:10px 16px;margin:12px 0;"
    "box-shadow:0 1px 3px #0002;overflow-wrap:anywhere}"
    ".card h2{margin:4px 0;font-size:1.15em}h1{font-size:1.5em;margin:16px 0 4px}"
    ".meta{color:var(--soft);font-size:.85em}.done{text-decoration:line-through;color:var(--soft)}"
    ".err{color:#e5484d;font-weight:600}.ok{color:#2eaa5c;font-weight:600}"
    "table{border-collapse:collapse;width:100%}td,th{padding:4px 8px;border-bottom:1px solid var(--line);"
    "text-align:left;vertical-align:top}.n{text-align:right;white-space:nowrap}"
    "input,textarea,button{font:inherit;color:inherit}"
    "input[type=text],textarea{width:100%;box-sizing:border-box;padding:6px;border:1px solid var(--line);"
    "border-radius:8px;background:var(--bg)}"
    "button{background:var(--accent);color:#fff;border:0;border-radius:8px;padding:6px 18px;cursor:pointer}"
    "ul{padding-left:22px;margin:6px 0}a{color:var(--accent)}"
    ".ink{display:block;width:100%;max-width:640px;height:auto;margin-top:8px;border-radius:8px;"
    "border:1px solid rgba(128,128,128,.3)}"
    "header input[type=search]{font:inherit;border:0;border-radius:8px;padding:1px 8px;width:9em;"
    "background:#fffc;color:#24303c}"
    "mark{background:#f5d46a;color:#24303c;border-radius:3px}"
    ".dup{color:var(--soft)}input[type=file]{max-width:100%}";

std::string page(const std::string& title, const std::string& body, bool nav = true)
{
    std::string o = "<!DOCTYPE html><html lang=\"en\"><head><meta charset=\"utf-8\">"
                    "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
                    "<title>Folio: " + htmlEscape(title) + "</title><style>" + kStyle + "</style></head><body><header>";
    o += "<a href=\"/\">Folio</a>";
    if (nav) {
        o += "<a href=\"/notes\">Notes</a><a href=\"/journal\">Journal</a><a href=\"/lists\">Lists</a>"
             "<a href=\"/contacts\">Contacts</a><a href=\"/calendar\">Calendar</a><a href=\"/todos\">To-Do</a>"
             "<a href=\"/expenses\">Expenses</a><a href=\"/memos\">Memos</a>"
             "<form method=\"get\" action=\"/search\" role=\"search\"><input type=\"search\" name=\"q\" "
             "placeholder=\"Search\" aria-label=\"Search Folio\" maxlength=\"100\"></form> "
             "<form method=\"post\" action=\"/logout\"><button>Sign out</button></form>";
    }
    o += "</header><main>" + body + "</main></body></html>";
    return o;
}

// After pairing from the QR code's link: on to / from this page (see above).
std::string connectedPage()
{
    return std::string("<!DOCTYPE html><html lang=\"en\"><head><meta charset=\"utf-8\">"
                       "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
                       "<meta http-equiv=\"refresh\" content=\"0;url=/\">"
                       "<title>Folio: Connected</title><style>") + kStyle +
           "</style></head><body><header><a href=\"/\">Folio</a></header><main>"
           "<p>Connected. <a href=\"/\">Continue to Folio</a></p></main></body></html>";
}

void html(transfer::Response& res, int status, const std::string& title, const std::string& body, bool nav = true)
{
    res.status = status;
    res.body = page(title, body, nav);
}

void redirect(transfer::Response& res, const std::string& to)
{
    res.status = 303;
    res.headers.emplace_back("Location", to);
    res.contentType = "text/plain; charset=utf-8";
    res.body = "See " + to + "\n";
}

void download(transfer::Response& res, const char* type, const std::string& name, std::string body)
{
    res.contentType = type;
    res.headers.emplace_back("Content-Disposition", "attachment; filename=\"" + name + "\"");
    res.body = std::move(body);
}

std::string newToken()
{
    return crypto::toHex(crypto::randomBytes(16));
}

std::string newCode()
{
    for (;;) {   // rejection sampling keeps every code equally likely
        const auto b = crypto::randomBytes(4);
        const uint32_t v = (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
        if (v >= 4294000000u) continue;
        char s[8];
        snprintf(s, sizeof s, "%06u", (unsigned)(v % 1000000u));
        return s;
    }
}

std::string num(long long v) { return std::to_string(v); }

std::string timeText(int minutes)
{
    char b[16];
    rtc::formatHM(b, sizeof b, minutes / 60 % 24, minutes % 60, settings().use24h);
    return b;
}

std::string whenMs(long long ms)
{
    if (!ms) return "";
    const LocalTime t = rtc::fromMs(ms);
    char hm[16];
    rtc::formatHM(hm, sizeof hm, t.hour, t.minute, settings().use24h);
    return date::formatShort(date::pack(t.year, t.month + 1, t.day)) + ", " + std::to_string(t.year) + " " + hm;
}

std::string dateText(int packed)
{
    if (!packed) return "";
    return date::formatShort(packed) + ", " + std::to_string(packed / 10000);
}

// "2026-12" -> year, month; false if malformed.
bool parseMonth(const std::string& s, int& y, int& m)
{
    if (s.size() != 7 || s[4] != '-') return false;
    y = atoi(s.substr(0, 4).c_str());
    m = atoi(s.substr(5, 2).c_str());
    return y >= 1900 && y <= 2999 && m >= 1 && m <= 12;
}

std::string monthKey(int y, int m)
{
    char b[16];
    snprintf(b, sizeof b, "%04d-%02d", y, m);
    return b;
}

// ------------------------------------------------------------------- pages
std::string pairPage(const std::string& message)
{
    return "<h1>Connect to Folio</h1><div class=\"card\"><p>Type the 6-digit code shown on your 3DS.</p>" + message +
           "<form method=\"post\" action=\"/pair\"><p><input type=\"text\" name=\"code\" inputmode=\"numeric\" "
           "autocomplete=\"off\" maxlength=\"6\" pattern=\"[0-9]{6}\" autofocus required style=\"max-width:10em;"
           "font-size:1.6em;letter-spacing:.2em\"></p><p><button>Connect</button></p></form></div>";
}

// Journal and Expenses with their own password (core/AppVault): never served.
const char* const kProtectedNote =
    "<div class=\"card\"><p>Protected with its own password on the 3DS. Open it there to read it.</p></div>";

std::string homePage()
{
    const int today = date::today();
    const date::Ymd t = date::unpack(today);
    int textNotes = 0;
    textNotes = (int)notes::all().size();
    std::string o = "<h1>Your Folio</h1><div class=\"card\"><h2>Read</h2><ul>";
    o += "<li><a href=\"/notes\">Notes</a> <span class=\"meta\">" + num(textNotes) + "</span></li>";
    o += "<li><a href=\"/journal\">Journal</a> <span class=\"meta\">" +
         (journal::isProtected() ? std::string("protected") : num(journal::all().size()) + " entries") + "</span></li>";
    o += "<li><a href=\"/lists\">Lists</a> <span class=\"meta\">" + num(lists::all().size()) + "</span></li>";
    o += "<li><a href=\"/contacts\">Contacts</a> <span class=\"meta\">" + num(contacts::all().size()) + "</span></li>";
    o += "<li><a href=\"/calendar\">Calendar</a> <span class=\"meta\">" + num(events::all().size()) + " events</span></li>";
    o += "<li><a href=\"/todos\">To-Do</a> <span class=\"meta\">" + num(todos::all().size()) + " tasks</span></li>";
    o += "<li><a href=\"/expenses\">Expenses</a> <span class=\"meta\">" +
         std::string(expenses::isProtected() ? "protected" : "this month") + "</span></li>";
    o += "<li><a href=\"/memos\">Voice memos</a> <span class=\"meta\">" +
         (memos::blocked() ? std::string("locked") : num(memos::all().size())) + "</span></li></ul>";
    o += "<form method=\"get\" action=\"/search\"><p><input type=\"text\" name=\"q\" maxlength=\"100\" "
         "placeholder=\"Search notes, contacts, calendar, to-dos and lists\" aria-label=\"Search\"></p></form></div>";
    o += "<div class=\"card\"><h2>Write</h2><ul><li><a href=\"/notes/new\">New note</a></li>"
         "<li><a href=\"/lists\">Add items to a list</a></li>"
         "<li><a href=\"/import\">Import contacts or a calendar</a> <span class=\"meta\">from a .vcf or .ics "
         "file</span></li></ul></div>";
    o += "<div class=\"card\"><h2>Download</h2><ul>"
         "<li><a href=\"/contacts.vcf\">Contacts</a> <span class=\"meta\">vCard (.vcf)</span></li>"
         "<li><a href=\"/calendar.ics\">Calendar</a> <span class=\"meta\">iCalendar (.ics)</span></li>"
         "<li><a href=\"/memos\">Voice memos</a> <span class=\"meta\">Opus or WAV, one at a time</span></li>"
         "<li><a href=\"/notes\">Scribbles</a> <span class=\"meta\">SVG or PNG, under each one on the Notes "
         "page</span></li>"
         "<li><a href=\"/expenses.csv?m=" + monthKey(t.y, t.m) + "\">Expenses this month</a> "
         "<span class=\"meta\">CSV (other months: on the Expenses page)</span></li>"
         "<li><a href=\"/backup.tar\">Full backup</a> <span class=\"meta\">.tar of everything Folio keeps. "
         "To restore it, unpack it into <code>sdmc:/3ds/Folio/backups/</code> and pick it in Settings &rarr; Backup "
         "&amp; restore. Encrypted data stays encrypted.</span></li></ul></div>";
    return o;
}

// A scribble's strokes and page, false if the ink can't be read.
bool loadScribble(int noteId, std::vector<ScribbleScene::Stroke>& strokes, int& bg)
{
    std::string data;
    if (secure::read(datastores::scribbleFile(noteId), data) != secure::Read::Ok) return false;
    bg = 0;
    const bool ok = ScribbleScene::decode(data, strokes, &bg);
    secmem::wipe(data);
    return ok;
}

uint32_t rgbOf(uint32_t c)   // citro2d's ABGR to 0xRRGGBB
{
    return (c & 0xFF) << 16 | (c >> 8 & 0xFF) << 8 | (c >> 16 & 0xFF);
}

// A scribble as SVG: inline in the page (the page's CSP allows no images,
// but inline SVG is part of the page), or `standalone` as a file of its own.
// "" if the ink can't be read.
std::string scribbleSvg(int noteId, bool standalone = false)
{
    std::vector<ScribbleScene::Stroke> strokes;
    int bg = 0;
    if (!loadScribble(noteId, strokes, bg)) return "";
    auto css = [](uint32_t c) {
        char b[8];
        snprintf(b, sizeof b, "#%06x", (unsigned)rgbOf(c));
        return std::string(b);
    };
    std::string o = standalone ? "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<svg xmlns=\"http://www.w3.org/2000/svg\" "
                                 "width=\"640\" height=\"400\" viewBox=\"0 0 320 200\">"
                               : "<svg class=\"ink\" viewBox=\"0 0 320 200\" role=\"img\" aria-label=\"Scribble\">";
    o += "<rect width=\"320\" height=\"200\" fill=\"" + css(ScribbleScene::bgColor(bg)) + "\"/>";
    char num[96];
    for (const auto& st : strokes) {
        if (st.pts.empty()) continue;
        const std::string col = css(ScribbleScene::inkOn(st.color, bg));
        if (st.pts.size() == 1) {   // a dot: square when thin, as on the 3DS
            const float w = st.width, x = st.pts[0].x - w * 0.5f, y = st.pts[0].y - w * 0.5f;
            if (st.width > 2) snprintf(num, sizeof num, "<circle cx=\"%d\" cy=\"%d\" r=\"%.1f\"", st.pts[0].x, st.pts[0].y, w * 0.5f);
            else snprintf(num, sizeof num, "<rect x=\"%.1f\" y=\"%.1f\" width=\"%d\" height=\"%d\"", x, y, st.width, st.width);
            o += num;
            o += " fill=\"" + col + "\"/>";
            continue;
        }
        o += "<polyline fill=\"none\" stroke=\"" + col + "\" stroke-width=\"" + std::to_string(st.width) +
             "\" stroke-linecap=\"" + (st.width > 2 ? "round" : "square") + "\" stroke-linejoin=\"round\" points=\"";
        for (const auto& p : st.pts) {
            snprintf(num, sizeof num, "%d,%d ", p.x, p.y);
            o += num;
        }
        o += "\"/>";
    }
    return o + "</svg>" + (standalone ? "\n" : "");
}

// The same as a PNG, twice the 3DS's size. "" if the ink can't be read.
std::string scribblePng(int noteId)
{
    std::vector<ScribbleScene::Stroke> strokes;
    int bg = 0;
    if (!loadScribble(noteId, strokes, bg)) return "";
    std::vector<inkimg::Stroke> ink;
    ink.reserve(strokes.size());
    for (const auto& st : strokes) {
        inkimg::Stroke s;
        s.rgb = rgbOf(ScribbleScene::inkOn(st.color, bg));
        s.width = st.width;
        s.pts.reserve(st.pts.size());
        for (const auto& p : st.pts) s.pts.push_back({p.x, p.y});
        ink.push_back(std::move(s));
    }
    return inkimg::scribblePng(320, 200, 2, rgbOf(ScribbleScene::bgColor(bg)), ink);
}

std::string scribbleTitle(const Note& n) { return n.body.empty() ? std::string("Scribble") : n.title(); }

std::string notesPage(const std::string& flash)
{
    std::string o = "<h1>Notes</h1>" + flash + "<p><a href=\"/notes/new\">New note</a></p>";
    const auto& cats = notes::categories();
    int shown = 0;
    for (const Note& n : notes::all()) {
        const std::string cat = n.category >= 0 && n.category < (int)cats.size() ? cats[n.category] : "";
        o += "<div class=\"card\" id=\"note-" + num(n.id) + "\"><h2>" + htmlEscape(n.scribble ? scribbleTitle(n) : n.title()) +
             "</h2>";
        o += "<div class=\"meta\">" + htmlEscape(cat) + (n.pinned ? " &middot; pinned" : "") + " &middot; " +
             htmlEscape(whenMs(n.modified)) + "</div>";
        if (n.scribble) {
            const std::string svg = scribbleSvg(n.id);
            o += svg.empty() ? "<p class=\"meta\">A scribble that couldn't be read.</p>"
                             : svg + "<p class=\"meta\">Download: <a href=\"/scribble.png?id=" + num(n.id) + "\">PNG</a> "
                               "&middot; <a href=\"/scribble.svg?id=" + num(n.id) + "\">SVG</a></p>";
        }
        else {
            const size_t nl = n.body.find('\n');   // the text under the title, line breaks kept
            if (nl != std::string::npos && nl + 1 < n.body.size()) o += "<p>" + htmlLines(n.body.substr(nl + 1)) + "</p>";
        }
        o += "</div>";
        shown++;
    }
    if (!shown) o += "<p class=\"meta\">No notes yet.</p>";
    return o;
}

std::string newNotePage(const std::string& message, const std::string& title, const std::string& body)
{
    return "<h1>New note</h1>" + message +
           "<div class=\"card\"><form method=\"post\" action=\"/notes/new\" accept-charset=\"utf-8\">"
           "<p><label>Title<br><input type=\"text\" name=\"title\" maxlength=\"200\" autofocus value=\"" +
           htmlEscape(title) + "\"></label></p><p><label>Text<br><textarea name=\"body\" rows=\"14\">" + htmlEscape(body) +
           "</textarea></label></p><p><button>Save to Folio</button></p></form></div>";
}

std::string journalPage(int pageNo)
{
    static const char* const kMood[] = {"", "Awful", "Bad", "Okay", "Good", "Great"};
    const auto& all = journal::all();
    const int pages = std::max(1, ((int)all.size() + kJournalPage - 1) / kJournalPage);
    pageNo = std::clamp(pageNo, 1, pages);
    std::string o = "<h1>Journal</h1>";
    if (journal::isProtected()) return o + kProtectedNote;   // its own password: nothing is served
    if (journal::blocked()) o += "<p class=\"err\">The journal couldn't be read.</p>";
    if (all.empty()) o += "<p class=\"meta\">No entries yet.</p>";
    for (int i = (pageNo - 1) * kJournalPage; i < std::min((int)all.size(), pageNo * kJournalPage); i++) {
        const JournalEntry& e = all[i];
        o += "<div class=\"card\"><h2>" + htmlEscape(date::formatLong(e.date)) + "</h2>";
        if (e.mood >= 1 && e.mood <= journal::kMoods) o += "<div class=\"meta\">Mood: " + std::string(kMood[e.mood]) + "</div>";
        o += "<p>" + htmlLines(e.text) + "</p></div>";
    }
    if (pages > 1) {
        o += "<p>";
        if (pageNo > 1) o += "<a href=\"/journal?page=" + num(pageNo - 1) + "\">&larr; Newer</a> ";
        o += "Page " + num(pageNo) + " of " + num(pages);
        if (pageNo < pages) o += " <a href=\"/journal?page=" + num(pageNo + 1) + "\">Older &rarr;</a>";
        o += "</p>";
    }
    return o;
}

std::string listsPage(const std::string& flash)
{
    std::string o = "<h1>Lists</h1>" + flash;
    if (lists::all().empty()) o += "<p class=\"meta\">No lists yet: make one on the 3DS first.</p>";
    for (const CheckList& l : lists::all()) {
        o += "<div class=\"card\" id=\"list-" + num(l.id) + "\"><h2>" + htmlEscape(l.name.empty() ? "List" : l.name) + "</h2>";
        o += "<div class=\"meta\">" + num(listmath::openCount(l.items)) + " to do, " + num(listmath::doneCount(l.items)) +
             " done</div><ul>";
        for (int pass = 0; pass < 2; pass++)
            for (const listmath::Item& it : l.items) {
                if (it.done != (pass == 1)) continue;
                o += std::string("<li") + (it.done ? " class=\"done\"" : "") + ">" + htmlEscape(listmath::withQty(it.text, it.qty)) + "</li>";
            }
        o += "</ul><form method=\"post\" action=\"/lists/add\" accept-charset=\"utf-8\"><input type=\"hidden\" name=\"id\" "
             "value=\"" + num(l.id) + "\"><p><textarea name=\"items\" rows=\"3\" placeholder=\"Add items, one per line "
             "(&quot;2x Eggs&quot; sets a quantity)\"></textarea></p><p><button>Add</button></p></form></div>";
    }
    return o;
}

std::string contactsPage()
{
    std::string o = "<h1>Contacts</h1><p><a href=\"/contacts.vcf\">Download all as .vcf</a> &middot; "
                    "<a href=\"/import\">Import a .vcf file</a></p>";
    if (contacts::all().empty()) o += "<p class=\"meta\">No contacts yet.</p>";
    for (const Contact& c : contacts::all()) {
        o += "<div class=\"card\" id=\"contact-" + num(c.id) + "\"><h2>" + htmlEscape(c.displayName()) + "</h2>";
        if (!c.company.empty() && c.displayName() != c.company) o += "<div class=\"meta\">" + htmlEscape(c.company) + "</div>";
        o += "<table>";
        auto row = [&](const char* label, const std::string& v) {
            if (!v.empty()) o += std::string("<tr><th>") + label + "</th><td>" + htmlLines(v) + "</td></tr>";
        };
        row("Mobile", c.mobile);
        row("Home", c.home);
        row("Work", c.work);
        row("Email", c.email);
        row("Address", c.address);
        if (c.birthday) {
            const date::Ymd b = date::unpack(c.birthday);
            row("Birthday", std::string(date::monthShort(b.m)) + " " + num(b.d) + (b.y ? ", " + num(b.y) : ""));
        }
        row("Notes", c.notes);
        o += "</table></div>";
    }
    return o;
}

std::string calendarPage()
{
    const int today = date::today();
    std::string o = "<h1>Calendar</h1><p><a href=\"/calendar.ics\">Download as .ics</a> &middot; "
                    "<a href=\"/import\">Import an .ics file</a></p>";
    o += "<div class=\"card\"><h2>Next " + num(kAgendaDays) + " days</h2>";
    bool any = false;
    for (int k = 0; k < kAgendaDays; k++) {
        const int d = date::addDays(today, k);
        std::vector<const Event*> day;
        for (const Event& e : events::all())
            if (events::occursOn(e, d)) day.push_back(&e);
        if (day.empty()) continue;
        std::stable_sort(day.begin(), day.end(), [](const Event* a, const Event* b) {
            if (a->allDay != b->allDay) return a->allDay;
            return a->start < b->start;
        });
        any = true;
        const std::string rel = date::relative(d), shortDay = date::formatShort(d);
        o += "<h3>" + htmlEscape(rel) + (rel == shortDay ? "" : " <span class=\"meta\">" + htmlEscape(shortDay) + "</span>") + "</h3><table>";
        for (const Event* e : day) {
            o += "<tr><td style=\"width:11em;white-space:nowrap\">" +
                 (e->allDay ? std::string("All day") : timeText(e->start) + "&ndash;" + timeText(e->end)) + "</td><td>" +
                 htmlEscape(e->title) + (e->notes.empty() ? "" : "<div class=\"meta\">" + htmlLines(e->notes) + "</div>") +
                 "</td></tr>";
        }
        o += "</table>";
    }
    if (!any) o += "<p class=\"meta\">Nothing coming up.</p>";
    o += "</div><div class=\"card\"><h2>All events</h2><table><tr><th>First date</th><th>Event</th><th>Repeats</th></tr>";
    std::vector<const Event*> all;
    for (const Event& e : events::all()) all.push_back(&e);
    std::stable_sort(all.begin(), all.end(), [](const Event* a, const Event* b) { return a->date < b->date; });
    for (const Event* e : all) {
        o += "<tr id=\"event-" + num(e->id) + "\"><td>" + htmlEscape(dateText(e->date)) + "</td><td>" + htmlEscape(e->title) + "</td><td>" +
             (e->repeat ? events::repeatName(e->repeat) : "") + "</td></tr>";
    }
    return o + "</table></div>";
}

std::string todosPage()
{
    static const char* const kGroups[] = {"Today", "Upcoming", "Someday", "Done"};
    std::string o = "<h1>To-Do</h1>";
    for (int g = 0; g < 4; g++) {
        const std::vector<int> idx = todos::inGroup((todos::Group)g);
        o += "<div class=\"card\"><h2>" + std::string(kGroups[g]) + " <span class=\"meta\">" + num(idx.size()) + "</span></h2>";
        if (idx.empty()) {
            o += "<p class=\"meta\">Nothing here.</p></div>";
            continue;
        }
        o += "<table>";
        for (int i : idx) {
            const Task& t = todos::all()[i];
            o += "<tr id=\"task-" + num(t.id) + "\"><td class=\"n\">P" + num(t.priority) + "</td><td" + (t.done ? " class=\"done\"" : "") + ">" +
                 htmlEscape(t.title) + (t.notes.empty() ? "" : "<div class=\"meta\">" + htmlLines(t.notes) + "</div>") +
                 "</td><td class=\"n\">" + htmlEscape(t.done ? (t.doneOn ? "Done " + date::formatShort(t.doneOn) : "Done")
                                                             : (t.due ? date::relative(t.due) : "")) + "</td></tr>";
        }
        o += "</table></div>";
    }
    return o;
}

std::string expensesPage(int y, int m)
{
    if (expenses::isProtected()) return "<h1>Expenses</h1>" + std::string(kProtectedNote);   // its own password
    const std::string& cur = expenses::currency();
    const auto& all = expenses::all();
    const money::MonthTotals tot = money::totalsFor(all, y, m);
    const int prev = date::addMonths(date::pack(y, m, 1), -1), next = date::addMonths(date::pack(y, m, 1), 1);
    const date::Ymd p = date::unpack(prev), n = date::unpack(next);
    std::string o = "<h1>Expenses: " + std::string(rtc::monthName(m - 1)) + " " + num(y) + "</h1>";
    o += "<p><a href=\"/expenses?m=" + monthKey(p.y, p.m) + "\">&larr; " + date::monthShort(p.m) + "</a> &middot; "
         "<a href=\"/expenses?m=" + monthKey(n.y, n.m) + "\">" + date::monthShort(n.m) + " &rarr;</a> &middot; "
         "<a href=\"/expenses.csv?m=" + monthKey(y, m) + "\">Download this month as CSV</a></p>";
    o += "<div class=\"card\"><table><tr><th>Spent</th><td class=\"n\">" + htmlEscape(money::format(tot.spent, cur)) + "</td></tr>";
    if (tot.income) o += "<tr><th>Income</th><td class=\"n\">" + htmlEscape(money::format(tot.income, cur, true)) + "</td></tr>";
    if (expenses::budget() > 0) {
        const money::BudgetStatus b = money::budgetStatus(expenses::budget(), tot.spent, y, m, date::today());
        o += "<tr><th>Budget</th><td class=\"n\">" + htmlEscape(money::format(expenses::budget(), cur)) + "</td></tr>";
        o += "<tr><th>" + std::string(b.left < 0 ? "Over" : "Left") + "</th><td class=\"n\">" +
             htmlEscape(money::format(b.left < 0 ? -b.left : b.left, cur)) + "</td></tr>";
    }
    for (int c = 0; c < kExpenseCategories; c++)
        if (tot.byCategory[c])
            o += "<tr><td>" + htmlEscape(expenses::categoryName(c)) + "</td><td class=\"n\">" +
                 htmlEscape(money::format(tot.byCategory[c], cur)) + "</td></tr>";
    o += "</table></div>";

    const std::vector<money::DayRow> rows = money::groupByDay(all, y, m);
    if (rows.empty()) return o + "<p class=\"meta\">No entries this month.</p>";
    o += "<div class=\"card\"><table>";
    for (const money::DayRow& r : rows) {
        if (r.header) {
            o += "<tr><th colspan=\"2\">" + htmlEscape(date::formatShort(r.date)) + "</th><th class=\"n\">" +
                 htmlEscape(money::format(r.spent, cur)) + "</th></tr>";
            continue;
        }
        const Expense& e = all[r.index];
        o += "<tr><td>" + htmlEscape(e.income ? std::string("Income") : expenses::categoryName(e.category)) + "</td><td>" +
             htmlEscape(e.note) + "</td><td class=\"n\">" + htmlEscape(money::format(e.cents, cur, e.income)) + "</td></tr>";
    }
    return o + "</table></div>";
}

// ------------------------------------------------------------ voice memos
std::string durationText(long long ms)
{
    const long long s = ms / 1000;
    char b[24];
    snprintf(b, sizeof b, "%lld:%02lld", s / 60, s % 60);
    return b;
}

std::string memosPage()
{
    std::string o = "<h1>Voice memos</h1>";
    if (memos::blocked()) return o + "<div class=\"card\"><p class=\"err\">The memos couldn't be read on the 3DS.</p></div>";
    if (memos::all().empty()) return o + "<p class=\"meta\">No memos yet.</p>";
    o += "<p class=\"meta\"><b>WAV</b> plays on any computer or phone (mono; made from the compressed memo as it "
         "downloads, so it's bigger). <b>Opus</b> is the memo as Folio keeps it, compressed (most browsers, phones "
         "and VLC play <code>.opus</code>). Memos not compressed yet download as WAV only.</p>"
         "<div class=\"card\"><table><tr><th>Memo</th><th>Recorded</th><th class=\"n\">Length</th><th></th></tr>";
    for (const Memo& m : memos::all()) {
        const bool opus = memos::audioInfo(m.id).format == memos::Format::Opus;
        o += "<tr><td>" + htmlEscape(m.name.empty() ? memos::defaultName(m.created) : m.name) + "</td><td>" +
             htmlEscape(whenMs(m.created)) + "</td><td class=\"n\">" + durationText(m.durationMs()) +
             "</td><td class=\"n\"><a href=\"/memo.wav?id=" + num(m.id) + "\">WAV</a>" +
             (opus ? " &middot; <a href=\"/memo.opus?id=" + num(m.id) + "\">Opus</a>" : std::string()) + "</td></tr>";
    }
    return o + "</table></div>";
}

// A memo as a WAV file, a block at a time: the 44-byte header, then the
// samples as they're read (and decrypted) from the card. The length is
// promised up front, so a file that turns out shorter is padded with
// silence (and one that's longer is cut); damage ends the download early.
class MemoWavBody : public transfer::Body {
public:
    MemoWavBody(std::unique_ptr<memos::AudioStream> in, uint32_t samples)
        : in_(std::move(in)), buf_(memofmt::wavHeader(samples, in_->rate())), left_((uint64_t)samples * 2) {}

    long read(char* out, size_t max) override
    {
        if (pos_ >= buf_.size()) {
            if (left_ == 0) return 0;
            buf_.clear();
            pos_ = 0;
            if (!ended_ && !in_->next(buf_)) {
                ended_ = true;
                if (in_->failed()) return -1;
            }
            if (ended_) buf_.assign((size_t)std::min<uint64_t>(left_, 32768), '\0');   // silence to the promised length
            if (buf_.size() > left_) buf_.resize((size_t)left_);
            left_ -= buf_.size();
        }
        const size_t n = std::min(max, buf_.size() - pos_);
        memcpy(out, buf_.data() + pos_, n);
        pos_ += n;
        return (long)n;
    }

private:
    std::unique_ptr<memos::AudioStream> in_;
    std::string buf_;   // the header, then each block of samples
    size_t pos_ = 0;
    uint64_t left_;     // sample bytes still to send
    bool ended_ = false;
};

// A compressed memo's .opus file as it is, decrypted a block at a time.
class MemoOpusBody : public transfer::Body {
public:
    explicit MemoOpusBody(std::unique_ptr<memos::OpusStream> in) : in_(std::move(in)) {}

    long read(char* out, size_t max) override
    {
        if (pos_ >= buf_.size()) {
            pos_ = 0;
            if (!in_->next(buf_)) return in_->failed() ? -1 : 0;
        }
        const size_t n = std::min(max, buf_.size() - pos_);
        memcpy(out, buf_.data() + pos_, n);
        pos_ += n;
        return (long)n;
    }

private:
    std::unique_ptr<memos::OpusStream> in_;
    std::string buf_;
    size_t pos_ = 0;
};

// ------------------------------------------------------------------ import
constexpr const char* kImportForm =
    "<div class=\"card\"><form method=\"post\" action=\"/import\" enctype=\"multipart/form-data\" accept-charset=\"utf-8\">"
    "<p><label>A contacts file (<code>.vcf</code>) or a calendar file (<code>.ics</code>, <code>.vcs</code>)<br>"
    "<input type=\"file\" name=\"file\" accept=\".vcf,.vcard,.ics,.vcs,.ical,text/vcard,text/calendar\"></label></p>"
    "<p><label>Or paste its text here<br><textarea name=\"text\" rows=\"8\" placeholder=\"BEGIN:VCARD ...\">"
    "</textarea></label></p><p><button>Read the file</button></p></form>"
    "<p class=\"meta\">Up to 4 MB. Nothing is added yet: you'll see what's in the file first and pick what to add. "
    "Contact photos are left out (Folio doesn't keep them), so a phone's whole address book usually fits; if it "
    "doesn't, export it without photos. Calendar to-dos go to To-Do.</p></div>";

std::string importPage(const std::string& message)
{
    return "<h1>Import contacts or a calendar</h1>" + message + kImportForm;
}

std::string entryDetail(const importer::Entry& e)
{
    switch (e.kind) {
    case importer::Kind::Contact: {
        const Contact& c = e.contact;
        std::string d = !c.mobile.empty() ? c.mobile : !c.home.empty() ? c.home : c.work;
        if (!c.email.empty()) d += (d.empty() ? "" : ", ") + c.email;
        if (d.empty()) d = c.company;
        return d;
    }
    case importer::Kind::Event: {
        const Event& v = e.event;
        std::string d = dateText(v.date) + (v.allDay ? ", all day" : ", " + timeText(v.start) + "\xE2\x80\x93" + timeText(v.end));
        if (v.repeat) d += std::string(", repeats ") + events::repeatName(v.repeat);
        return d;
    }
    case importer::Kind::Task: {
        const Task& t = e.task;
        return (t.due ? "Due " + dateText(t.due) : std::string("No due date")) + (t.done ? ", done" : "");
    }
    }
    return "";
}

std::string countText(int n, const char* one, const char* many) { return num(n) + " " + (n == 1 ? one : many); }

std::string previewPage(const std::vector<importer::Entry>& entries, const std::string& id, const importer::Result& r,
                        const std::string& fileName)
{
    int kinds[3] = {0, 0, 0}, fresh = 0;
    for (const importer::Entry& e : entries) {
        kinds[(int)e.kind]++;
        fresh += e.dup == importer::Dup::None;
    }
    std::string what;
    auto add = [&](int n, const char* one, const char* many) {
        if (n) what += (what.empty() ? "" : ", ") + countText(n, one, many);
    };
    add(kinds[0], "contact", "contacts");
    add(kinds[1], "event", "events");
    add(kinds[2], "to-do", "to-dos");
    std::string o = "<h1>Import: check what's in it</h1><div class=\"card\"><p>" +
                    (fileName.empty() ? std::string("The text") : "<b>" + htmlEscape(fileName) + "</b>") + " has " +
                    what + ". " + countText(fresh, "is new", "are new") +
                    (fresh < (int)entries.size() ? "; the others look like ones Folio already has (they're unticked)." : ".") +
                    "</p>";
    if (r.truncated) o += "<p class=\"err\">Only the first " + num(importer::kMaxEntries) + " are shown and can be added.</p>";
    if (r.skipped) o += "<p class=\"meta\">" + countText(r.skipped, "part", "parts") + " couldn't be read and " +
                        (r.skipped == 1 ? "is" : "are") + " left out.</p>";
    if (r.binaryDropped) o += "<p class=\"meta\">" + countText(r.binaryDropped, "photo or other picture", "photos and other pictures") +
                              " left out.</p>";
    o += "<p class=\"meta\">Nothing has been added yet. Untick anything you don't want, then add.</p></div>";
    o += "<form method=\"post\" action=\"/import/add\" accept-charset=\"utf-8\"><input type=\"hidden\" name=\"import\" value=\"" +
         htmlEscape(id) + "\"><p><button name=\"pick\" value=\"checked\">Add the ticked ones</button> "
         "<a href=\"/import\">Cancel</a></p><div class=\"card\"><table>";
    static const char* const kKind[] = {"Contact", "Event", "To-do"};
    for (size_t i = 0; i < entries.size(); i++) {
        const importer::Entry& e = entries[i];
        const bool dup = e.dup != importer::Dup::None;
        o += "<tr" + std::string(dup ? " class=\"dup\"" : "") + "><td><input type=\"checkbox\" name=\"e\" value=\"" + num(i) +
             "\" id=\"e" + num(i) + "\"" + (dup ? "" : " checked") + "></td><td><label for=\"e" + num(i) + "\">" +
             htmlEscape(importer::title(e)) + "</label><div class=\"meta\">" + kKind[(int)e.kind] + " &middot; " +
             htmlEscape(entryDetail(e)) + "</div></td><td class=\"meta\">" +
             (e.dup == importer::Dup::InFolio ? "Already in Folio" : e.dup == importer::Dup::InFile ? "Twice in this file" : "") +
             "</td></tr>";
    }
    return o + "</table></div><p><button name=\"pick\" value=\"checked\">Add the ticked ones</button></p></form>";
}

// ------------------------------------------------------------------ search
struct SearchHit {
    std::string title, snippet, href;
};

bool contains(const std::string& text, const std::string& lowerQuery)
{
    if (lowerQuery.size() > text.size()) return false;
    std::string t = text;
    for (char& c : t) c = (char)tolower((unsigned char)c);
    return t.find(lowerQuery) != std::string::npos;
}

std::string searchPage(const std::string& query)
{
    std::string o = "<h1>Search</h1><div class=\"card\"><form method=\"get\" action=\"/search\"><p><input type=\"text\" "
                    "name=\"q\" maxlength=\"100\" autofocus value=\"" + htmlEscape(query) + "\"></p><p><button>Search</button>"
                    "</p></form></div>";
    if (query.empty()) return o + "<p class=\"meta\">Type a word to look for in notes, contacts, the calendar, to-dos, "
                                  "lists, the journal and expenses (not when they're protected with their own password).</p>";
    static const char* const kGroup[] = {"To-Do", "Contacts", "Notes", "Calendar", "Countdowns", "Habits", "Journal"};
    std::vector<SearchHit> groups[findsearch::kKinds];
    for (const findsearch::Hit& h : findsearch::search(query)) {
        SearchHit x{h.title, h.snippet, ""};
        switch (h.kind) {
        case findsearch::TaskHit: x.href = "/todos#task-" + num(h.id); break;
        case findsearch::ContactHit: x.href = "/contacts#contact-" + num(h.id); break;
        case findsearch::NoteHit: {
            x.href = "/notes#note-" + num(h.id);
            const Note* n = notes::find(h.id);
            if (n && n->scribble) {
                x.title = scribbleTitle(*n);
                x.snippet = "Scribble";
            }
            break;
        }
        case findsearch::EventHit: x.href = "/calendar#event-" + num(h.id); break;
        case findsearch::JournalHit: {
            int page = 1;   // the journal page it's on (newest first, kJournalPage a page)
            const auto& all = journal::all();
            for (size_t i = 0; i < all.size(); i++)
                if (all[i].date == h.id) page = (int)i / kJournalPage + 1;
            x.href = "/journal?page=" + num(page);
            break;
        }
        default: break;   // countdowns and habits have no page here
        }
        if (groups[h.kind].size() < kMaxHitsPerKind) groups[h.kind].push_back(x);
    }
    std::string lq = query;
    for (char& c : lq) c = (char)tolower((unsigned char)c);
    // Lists: their names and items.
    std::vector<SearchHit> listHits;
    for (const CheckList& l : lists::all()) {
        const std::string name = l.name.empty() ? "List" : l.name;
        std::string found;
        int more = 0;
        for (const listmath::Item& it : l.items)
            if (contains(it.text, lq)) {
                if (found.empty()) found = listmath::withQty(it.text, it.qty);
                else more++;
            }
        if (found.empty() && !contains(name, lq)) continue;
        if (listHits.size() >= kMaxHitsPerKind) break;
        listHits.push_back({name, found.empty() ? num(l.items.size()) + " items" : found + (more ? " (and " + num(more) + " more)" : ""),
                            "/lists#list-" + num(l.id)});
    }
    // Expenses: the notes, unless Expenses has its own password.
    std::vector<SearchHit> expenseHits;
    if (!expenses::isProtected()) {
        const std::string& cur = expenses::currency();
        for (const Expense& e : expenses::all()) {
            const std::string note = e.note, cat = e.income ? std::string("Income") : expenses::categoryName(e.category);
            if (!contains(note, lq) && !contains(cat, lq)) continue;
            if (expenseHits.size() >= kMaxHitsPerKind) break;
            const date::Ymd d = date::unpack(e.date);
            expenseHits.push_back({note.empty() ? cat : note,
                                   htmlEscape(cat) + " &middot; " + htmlEscape(money::format(e.cents, cur, e.income)) +
                                       " &middot; " + htmlEscape(dateText(e.date)),
                                   "/expenses?m=" + monthKey(d.y, d.m)});
        }
    }

    int total = (int)(listHits.size() + expenseHits.size());
    for (const auto& g : groups) total += (int)g.size();
    if (!total) return o + "<p class=\"meta\">Nothing found for &ldquo;" + htmlEscape(query) + "&rdquo;.</p>";
    auto section = [&](const char* name, const std::vector<SearchHit>& hits, bool snippetIsHtml) {
        if (hits.empty()) return;
        o += "<div class=\"card\"><h2>" + std::string(name) + " <span class=\"meta\">" + num(hits.size()) +
             (hits.size() >= kMaxHitsPerKind ? "+" : "") + "</span></h2><ul>";
        for (const SearchHit& h : hits) {
            const std::string t = web::highlight(h.title.empty() ? std::string("Untitled") : h.title, query);
            o += "<li>" + (h.href.empty() ? t : "<a href=\"" + htmlEscape(h.href) + "\">" + t + "</a>");
            if (!h.snippet.empty())
                o += "<div class=\"meta\">" + (snippetIsHtml ? h.snippet : web::highlight(h.snippet, query)) + "</div>";
            o += "</li>";
        }
        o += "</ul></div>";
    };
    const int order[] = {findsearch::NoteHit, findsearch::ContactHit, findsearch::EventHit, findsearch::TaskHit};
    for (int k : order) section(kGroup[k], groups[k], false);
    section("Lists", listHits, false);
    section(kGroup[findsearch::JournalHit], groups[findsearch::JournalHit], false);
    section("Expenses", expenseHits, true);   // its line is built from escaped parts
    section(kGroup[findsearch::CountdownHit], groups[findsearch::CountdownHit], false);
    section(kGroup[findsearch::HabitHit], groups[findsearch::HabitHit], false);
    return o;
}

// ----------------------------------------------------------- backup as tar
// Streams the files Backup copies as a tar under "<yyyy-mm-dd_hhmmss>/", the
// folder name a backup has, so unpacking it into backups/ makes it one.
class TarBody : public transfer::Body {
public:
    // Built after the hold is taken: no memo's .wav is swapped for its .opus
    // while the archive (listed up front) is being sent.
    TarBody(std::unique_ptr<memos::CompressHold> hold, const std::string& folder, std::vector<std::string> files,
            std::vector<uint64_t> sizes)
        : hold_(std::move(hold)), folder_(folder), files_(std::move(files)), sizes_(std::move(sizes)) {}
    ~TarBody() override { if (f_) fclose(f_); }

    long read(char* buf, size_t max) override
    {
        if (max < 512) return -1;
        for (;;) {
            if (stage_ == Header) {
                if (index_ >= files_.size()) {   // two zero blocks end the archive
                    if (endBlocks_ >= 2) return 0;
                    memset(buf, 0, 512);
                    endBlocks_++;
                    return 512;
                }
                web::tarHeader((unsigned char*)buf, folder_ + "/" + files_[index_], sizes_[index_], (int64_t)time(nullptr));
                f_ = fopen(storage::path(files_[index_]).c_str(), "rb");
                left_ = sizes_[index_];
                stage_ = Data;
                return 512;
            }
            if (stage_ == Data) {
                if (left_ == 0) {
                    if (f_) fclose(f_);
                    f_ = nullptr;
                    const uint64_t pad = web::tarPadding(sizes_[index_]);
                    stage_ = Header;
                    index_++;
                    if (pad) {
                        memset(buf, 0, (size_t)pad);
                        return (long)pad;
                    }
                    continue;
                }
                const size_t want = (size_t)std::min<uint64_t>(left_, max);
                size_t got = f_ ? fread(buf, 1, want, f_) : 0;
                if (got < want) {   // the file shrank or vanished: keep the archive's shape
                    memset(buf + got, 0, want - got);
                    got = want;
                }
                left_ -= got;
                return (long)got;
            }
        }
    }

private:
    enum Stage { Header, Data } stage_ = Header;
    std::unique_ptr<memos::CompressHold> hold_;
    std::string folder_;
    std::vector<std::string> files_;
    std::vector<uint64_t> sizes_;
    size_t index_ = 0;
    FILE* f_ = nullptr;
    uint64_t left_ = 0;
    int endBlocks_ = 0;
};

} // namespace

// ================================================================ the site
void TransferSite::reset()
{
    code_ = newCode();
    tokens_.clear();
    throttle_ = web::PairThrottle();
    log_.clear();
    lastPeer_.clear();
    lastPeerMs_ = 0;
    std::vector<importer::Entry>().swap(pending_);
    pendingId_.clear();
    pendingSession_.clear();
}

bool TransferSite::admitUpload(const web::Request& head, const std::string& host, int port) const
{
    return web::hostMatches(head.header("host"), host, port) && head.method == "POST" && head.path == web::kUploadPath &&
           web::formFromSelf(head.header("origin"), head.header("sec-fetch-site"), web::httpsOrigin(host, port)) &&
           signedIn(head);
}

void TransferSite::importFile(const web::Request& req, transfer::Response& res)
{
    // The file (or the pasted text), as a range of the body: no copy.
    size_t offset = 0, length = 0;
    std::string fileName, pasted;
    const std::string type = req.header("content-type");
    std::vector<web::Part> parts;
    if (web::parseMultipart(type, req.body, parts)) {
        const web::Part* file = web::findPart(parts, "file");
        const web::Part* text = web::findPart(parts, "text");
        if (file && file->length) {
            offset = file->offset;
            length = file->length;
            fileName = web::cleanText(file->filename, 120, false);
        } else if (text) {
            offset = text->offset;
            length = text->length;
        }
    } else if (type.compare(0, 33, "application/x-www-form-urlencoded") == 0) {
        pasted = web::formValue(web::parseForm(req.body), "text");
        length = pasted.size();
    } else {
        html(res, 400, "Import", importPage("<p class=\"err\">That form didn't arrive whole. Please try again.</p>"));
        return;
    }
    const std::string& data = pasted.empty() ? req.body : pasted;
    if (!length) {
        html(res, 400, "Import", importPage("<p class=\"err\">Pick a file, or paste its text.</p>"));
        return;
    }
    if (length >= 2 && ((data[offset] == '\xFF' && data[offset + 1] == '\xFE') || (data[offset] == '\xFE' && data[offset + 1] == '\xFF'))) {
        html(res, 400, "Import", importPage("<p class=\"err\">That file is in UTF-16, which Folio can't read. Save or export it "
                                            "as UTF-8 and try again.</p>"));
        return;
    }
    const Settings& st = settings();
    const int utcOffset = st.homeZoneSet ? st.homeUtcOffset + (st.homeDst ? 60 : 0) : 0;
    importer::Result r = importer::parse(data, offset, length, utcOffset);
    if (!r.recognized || r.entries.empty()) {
        html(res, 400, "Import", importPage(r.recognized
            ? "<p class=\"err\">Nothing in that file could be read.</p>"
            : "<p class=\"err\">That doesn't look like a contacts (.vcf) or calendar (.ics) file.</p>"));
        return;
    }
    importer::markDuplicates(r.entries, contacts::all(), events::all(), todos::all());
    pending_.swap(r.entries);
    std::vector<importer::Entry>().swap(r.entries);
    pendingId_ = newToken();
    pendingSession_ = web::cookieValue(req.header("cookie"), kCookie);
    note("Reading an import: " + num(pending_.size()) + " entries");
    html(res, 200, "Import", previewPage(pending_, pendingId_, r, fileName));
}

void TransferSite::importAdd(const web::Request& req, transfer::Response& res)
{
    const web::Form f = web::parseForm(req.body);
    const std::string token = web::cookieValue(req.header("cookie"), kCookie);
    if (pendingId_.empty() || !web::sameSecret(web::formValue(f, "import"), pendingId_) || !web::sameSecret(token, pendingSession_)) {
        html(res, 409, "Import", importPage("<p class=\"err\">That import was already added or has expired. Pick the file "
                                            "again to see it.</p>"));
        return;
    }
    std::vector<bool> pick(pending_.size(), false);
    for (const auto& kv : f) {
        if (kv.first != "e") continue;
        char* end = nullptr;
        const long i = strtol(kv.second.c_str(), &end, 10);
        if (end && !*end && i >= 0 && (size_t)i < pick.size()) pick[(size_t)i] = true;
    }
    int added[3] = {0, 0, 0};
    for (size_t i = 0; i < pending_.size(); i++) {
        if (!pick[i]) continue;
        importer::Entry& e = pending_[i];
        switch (e.kind) {
        case importer::Kind::Contact:
            e.contact.id = contacts::newId();
            contacts::all().push_back(std::move(e.contact));
            break;
        case importer::Kind::Event:
            e.event.id = events::newId();
            events::all().push_back(std::move(e.event));
            break;
        case importer::Kind::Task:
            e.task.id = todos::newId();
            todos::all().push_back(std::move(e.task));
            break;
        }
        added[(int)e.kind]++;
    }
    std::vector<importer::Entry>().swap(pending_);
    pendingId_.clear();
    pendingSession_.clear();
    if (added[0]) { contacts::sort(); contacts::save(); }
    if (added[1]) events::save();
    if (added[2]) todos::save();
    std::string what;
    auto add = [&](int n, const char* one, const char* many, const char* href) {
        if (n) what += std::string(what.empty() ? "" : ", ") + "<a href=\"" + href + "\">" + countText(n, one, many) + "</a>";
    };
    add(added[0], "contact", "contacts", "/contacts");
    add(added[1], "event", "events", "/calendar");
    add(added[2], "to-do", "to-dos", "/todos");
    if (what.empty()) {
        html(res, 200, "Import", importPage("<p class=\"meta\">Nothing was ticked, so nothing was added.</p>"));
        return;
    }
    note("Imported " + num(added[0] + added[1] + added[2]) + " entries");
    html(res, 200, "Import", "<h1>Imported</h1><div class=\"card\"><p class=\"ok\">Added " + what + " to Folio.</p>"
                             "<p><a href=\"/import\">Import another file</a></p></div>");
}

void TransferSite::note(const std::string& text)
{
    log_.push_back({text, rtc::nowMs()});
    if (log_.size() > kMaxLog) log_.erase(log_.begin());
}

std::string TransferSite::activePeer(u64 nowMs) const
{
    return lastPeerMs_ && nowMs - lastPeerMs_ < 60000 ? lastPeer_ : "";
}

bool TransferSite::signedIn(const web::Request& req) const
{
    const std::string token = web::cookieValue(req.header("cookie"), kCookie);
    if (token.empty()) return false;
    bool ok = false;
    for (const std::string& t : tokens_) ok |= web::sameSecret(t, token);
    return ok;
}

void TransferSite::handle(const web::Request& req, const std::string& peer, transfer::Response& res,
                          const std::string& host, int port)
{
    // Only requests addressed to this console by its IP address (DNS rebinding guard).
    const std::string h = req.header("host");
    if (!web::hostMatches(h, host, port)) {
        html(res, 403, "Wrong address", "<p>Open Folio by the address shown on the 3DS.</p>", false);
        return;
    }
    const bool post = req.method == "POST";
    if (!post && req.method != "GET") {
        res.status = 405;
        res.contentType = "text/plain; charset=utf-8";
        res.body = "Method not allowed.\n";
        return;
    }
    // Forms must come from these pages (the session cookie is SameSite=Strict too).
    if (post) {
        if (!web::formFromSelf(req.header("origin"), req.header("sec-fetch-site"), web::httpsOrigin(host, port))) {
            html(res, 403, "Refused", "<p>That form came from another site.</p>", false);
            return;
        }
    }
    const web::Form query = web::parseForm(req.query);

    // ------------------------------------------------------------ pairing
    // The form posts the code; the QR code on the 3DS opens /pair?code=...
    std::string offered;
    if (web::pairRequest(req, offered)) {
        const u64 now = rtc::nowMs();
        const web::PairCheck check = web::checkPair(offered, code_, throttle_, now);
        secmem::wipe(offered);
        if (check == web::PairCheck::Wait) {
            html(res, 429, "Wait", pairPage("<p class=\"err\">Too many wrong codes. Try again in " +
                                            std::to_string(throttle_.secondsLeft(now)) + " seconds.</p>"), false);
            return;
        }
        if (check == web::PairCheck::Wrong) {
            note("Wrong code from " + peer);
            html(res, 403, "Connect", pairPage("<p class=\"err\">That isn't the code on the 3DS.</p>"), false);
            return;
        }
        const std::string token = newToken();
        tokens_.push_back(token);
        if ((int)tokens_.size() > kMaxSessions) tokens_.erase(tokens_.begin());
        note("Connected: " + peer);
        lastPeer_ = peer;
        lastPeerMs_ = rtc::nowMs();
        res.headers.emplace_back("Set-Cookie", web::sessionCookie(kCookie, token));
        // Off to / so the code leaves the address bar, and isn't sent on.
        res.headers.emplace_back("Referrer-Policy", "no-referrer");
        if (req.method == "POST") {
            redirect(res, "/");
            return;
        }
        // Opened from the QR code: the browser counts that visit as coming
        // from another site, and a redirect stays part of it, so it would
        // hold back the SameSite=Strict cookie just set and / would ask for
        // the code again. A page of our own moving on to / is same-site.
        res.status = 200;
        res.body = connectedPage();
        return;
    }
    if (!signedIn(req)) {
        if (post) html(res, 403, "Connect", pairPage("<p class=\"err\">Please connect again.</p>"), false);
        else if (req.path == "/") html(res, 200, "Connect", pairPage(""), false);
        else redirect(res, "/");
        return;
    }
    lastPeer_ = peer;
    lastPeerMs_ = rtc::nowMs();

    // ------------------------------------------------------- signed in
    const std::string& p = req.path;
    if (p == "/logout" && post) {
        const std::string token = web::cookieValue(req.header("cookie"), kCookie);
        tokens_.erase(std::remove_if(tokens_.begin(), tokens_.end(),
                                     [&](const std::string& t) { return web::sameSecret(t, token); }), tokens_.end());
        note("Signed out: " + peer);
        if (tokens_.empty()) lastPeerMs_ = 0;   // nobody connected any more
        res.headers.emplace_back("Set-Cookie", std::string(kCookie) + "=; Path=/; Max-Age=0; Secure; HttpOnly; SameSite=Strict");
        redirect(res, "/");
        return;
    }
    if (p == "/notes/new" && post) {
        const web::Form f = web::parseForm(req.body);
        const std::string title = web::cleanText(web::formValue(f, "title"), kTitleMax, false);
        const std::string body = web::cleanText(web::formValue(f, "body"), kNoteMax, true);
        std::string text = title.empty() ? body : body.empty() ? title : title + "\n" + body;
        if (text.empty()) {
            html(res, 400, "New note", newNotePage("<p class=\"err\">The note is empty.</p>", title, body));
            return;
        }
        if (text.size() > kNoteMax) text = web::cleanText(text, kNoteMax, true);
        Note n;
        n.id = notes::newId();
        n.body = text;
        n.modified = (long long)rtc::nowMs();
        notes::all().push_back(n);
        notes::sort();
        notes::save();
        note("New note: " + n.title());
        redirect(res, "/notes?added=1");
        return;
    }
    if (p == "/lists/add" && post) {
        const web::Form f = web::parseForm(req.body);
        CheckList* l = lists::find(atoi(web::formValue(f, "id").c_str()));
        if (!l) {
            html(res, 404, "Lists", "<p class=\"err\">That list is gone.</p>");
            return;
        }
        const std::string all = web::cleanText(web::formValue(f, "items"), kNoteMax * 4, true);
        int added = 0;
        size_t pos = 0;
        while (pos <= all.size() && added < kMaxItemsAtOnce) {
            size_t e = all.find('\n', pos);
            if (e == std::string::npos) e = all.size();
            const std::string line = web::cleanText(all.substr(pos, e - pos), kItemMax, false);
            pos = e + 1;
            if (line.empty()) continue;
            listmath::Item it;
            it.id = listmath::nextId(l->items);
            it.text = listmath::parseQty(line, it.qty);
            if (it.text.empty()) continue;
            l->items.push_back(it);
            added++;
        }
        if (added) {
            lists::save();
            note("Added " + std::to_string(added) + (added == 1 ? " item to " : " items to ") + (l->name.empty() ? "a list" : l->name));
        }
        redirect(res, "/lists?added=" + std::to_string(added) + "#list-" + std::to_string(l->id));
        return;
    }
    if (p == web::kUploadPath && post) {
        importFile(req, res);
        return;
    }
    if (p == "/import/add" && post) {
        importAdd(req, res);
        return;
    }
    if (post) {
        html(res, 404, "Not found", "<p>Nothing here.</p>");
        return;
    }

    if (p == "/") html(res, 200, "Home", homePage());
    else if (p == "/notes")
        html(res, 200, "Notes", notesPage(web::formValue(query, "added").empty() ? "" : "<p class=\"ok\">Saved to Folio.</p>"));
    else if (p == "/notes/new") html(res, 200, "New note", newNotePage("", "", ""));
    else if (p == "/journal") html(res, 200, "Journal", journalPage(atoi(web::formValue(query, "page").c_str())));
    else if (p == "/lists") {
        const std::string added = web::formValue(query, "added");
        html(res, 200, "Lists", listsPage(added.empty() ? "" : added == "0" ? "<p class=\"err\">Nothing to add.</p>"
                                                                             : "<p class=\"ok\">Added " + htmlEscape(added) + ".</p>"));
    } else if (p == "/contacts") html(res, 200, "Contacts", contactsPage());
    else if (p == "/calendar") html(res, 200, "Calendar", calendarPage());
    else if (p == "/todos") html(res, 200, "To-Do", todosPage());
    else if (p == "/expenses" || p == "/expenses.csv") {
        int y, m;
        if (!parseMonth(web::formValue(query, "m"), y, m)) {
            const date::Ymd t = date::unpack(date::today());
            y = t.y;
            m = t.m;
        }
        if (p == "/expenses") html(res, 200, "Expenses", expensesPage(y, m));
        else if (expenses::isProtected()) html(res, 403, "Expenses", expensesPage(y, m));
        else {
            download(res, "text/csv; charset=utf-8", "expenses-" + monthKey(y, m) + ".csv",
                     money::toCsv(expenses::all(), y, m, expenses::categoryNames()));
            note("Downloaded expenses " + monthKey(y, m));
        }
    } else if (p == "/import") {
        html(res, 200, "Import", importPage(""));
    } else if (p == "/search") {
        const std::string q = web::cleanText(web::formValue(query, "q"), kQueryMax, false);
        html(res, 200, "Search", searchPage(q));
    } else if (p == "/memos") {
        html(res, 200, "Voice memos", memosPage());
    } else if (p == "/memo.wav") {
        const Memo* m = memos::blocked() ? nullptr : memos::find(atoi(web::formValue(query, "id").c_str()));
        auto in = std::make_unique<memos::AudioStream>();
        const memos::Load l = m ? in->open(m->id) : memos::Load::Missing;
        if (l != memos::Load::Ok) {
            html(res, l == memos::Load::Missing ? 404 : 500, "Voice memos",
                 l == memos::Load::Missing ? "<p class=\"err\">That memo is gone.</p>"
                                           : "<p class=\"err\">That memo couldn't be read on the 3DS.</p>");
            return;
        }
        const uint32_t samples = std::min(in->knownSamples() ? in->knownSamples() : m->samples, memocodec::kMaxSamples);
        const std::string name = m->name.empty() ? memos::defaultName(m->created) : m->name;
        res.contentType = "audio/wav";
        res.headers.emplace_back("Content-Disposition", "attachment; filename=\"" + web::downloadName(name, "memo", ".wav") + "\"");
        res.streamLength = (long long)(memofmt::kWavHeader + (uint64_t)samples * 2);
        res.stream = std::make_unique<MemoWavBody>(std::move(in), samples);
        note("Downloading a memo");
    } else if (p == "/memo.opus") {
        const Memo* m = memos::blocked() ? nullptr : memos::find(atoi(web::formValue(query, "id").c_str()));
        auto in = std::make_unique<memos::OpusStream>();
        const memos::Load l = m ? in->open(m->id) : memos::Load::Missing;
        if (l != memos::Load::Ok) {
            html(res, l == memos::Load::Missing ? 404 : 500, "Voice memos",
                 l == memos::Load::Missing ? "<p class=\"err\">That memo is gone, or isn't compressed yet (download it as WAV).</p>"
                                           : "<p class=\"err\">That memo couldn't be read on the 3DS.</p>");
            return;
        }
        const std::string name = m->name.empty() ? memos::defaultName(m->created) : m->name;
        res.contentType = "audio/ogg";
        res.headers.emplace_back("Content-Disposition", "attachment; filename=\"" + web::downloadName(name, "memo", ".opus") + "\"");
        res.streamLength = in->bytes();
        res.stream = std::make_unique<MemoOpusBody>(std::move(in));
        note("Downloading a memo");
    } else if (p == "/scribble.svg" || p == "/scribble.png") {
        const Note* n = notes::find(atoi(web::formValue(query, "id").c_str()));
        const bool png = p == "/scribble.png";
        std::string body = n && n->scribble ? (png ? scribblePng(n->id) : scribbleSvg(n->id, true)) : "";
        if (body.empty()) {
            html(res, 404, "Notes", "<p class=\"err\">That scribble is gone, or couldn't be read.</p>");
            return;
        }
        download(res, png ? "image/png" : "image/svg+xml", web::downloadName(scribbleTitle(*n), "scribble", png ? ".png" : ".svg"),
                 std::move(body));
        note("Downloaded a scribble");
    } else if (p == "/contacts.vcf") {
        download(res, "text/vcard; charset=utf-8", "contacts.vcf", contacts::vcfText());
        note("Downloaded contacts");
    } else if (p == "/calendar.ics") {
        const LocalTime t = rtc::now();
        char stamp[48];
        snprintf(stamp, sizeof stamp, "%04d%02d%02dT%02d%02d%02dZ", t.year, t.month + 1, t.day, t.hour, t.minute, t.second);
        download(res, "text/calendar; charset=utf-8", "folio-calendar.ics", web::icsText(events::all(), stamp));
        note("Downloaded calendar");
    } else if (p == "/backup.tar") {
        storage::flush();   // so the files on the card are current
        auto hold = std::make_unique<memos::CompressHold>();
        std::vector<std::string> files = backup::files();
        std::vector<uint64_t> sizes;
        std::vector<std::string> kept;
        for (const std::string& f : files) {
            struct stat st;
            if (stat(storage::path(f).c_str(), &st) != 0 || f.size() > 70) continue;
            kept.push_back(f);
            sizes.push_back((uint64_t)st.st_size);
        }
        const LocalTime t = rtc::now();
        char folder[48];
        snprintf(folder, sizeof folder, "%04d-%02d-%02d_%02d%02d%02d", t.year, t.month + 1, t.day, t.hour, t.minute, t.second);
        res.contentType = "application/x-tar";
        res.headers.emplace_back("Content-Disposition", "attachment; filename=\"folio-backup-" + std::string(folder) + ".tar\"");
        res.streamLength = (long long)web::tarSize(sizes);
        res.stream = std::make_unique<TarBody>(std::move(hold), folder, std::move(kept), std::move(sizes));
        note("Downloading a backup");
    } else {
        html(res, 404, "Not found", "<p>Nothing here. <a href=\"/\">Home</a></p>");
    }
}
