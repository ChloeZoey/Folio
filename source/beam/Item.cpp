#include "beam/Item.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "apps/TransferMath.hpp"
#include "beam/MiniJson.hpp"
#include "core/Date.hpp"

namespace beam {

namespace {
// Single-line fields lose line breaks; multi-line ones keep them.
std::string line(const std::string& s, size_t max) { return web::cleanText(s, max, false); }
std::string block(const std::string& s, size_t max) { return web::cleanText(s, max, true); }

const char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string b64(const std::string& in)
{
    std::string o;
    for (size_t i = 0; i < in.size(); i += 3) {
        uint32_t v = (uint8_t)in[i] << 16;
        if (i + 1 < in.size()) v |= (uint8_t)in[i + 1] << 8;
        if (i + 2 < in.size()) v |= (uint8_t)in[i + 2];
        o += kB64[v >> 18 & 63];
        o += kB64[v >> 12 & 63];
        o += i + 1 < in.size() ? kB64[v >> 6 & 63] : '=';
        o += i + 2 < in.size() ? kB64[v & 63] : '=';
    }
    return o;
}

bool unb64(const std::string& in, std::string& out)
{
    out.clear();
    uint32_t v = 0;
    int bits = 0;
    for (char c : in) {
        if (c == '=') break;
        const char* p = c ? strchr(kB64, c) : nullptr;
        if (!p) return false;
        v = v << 6 | (uint32_t)(p - kB64);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out += (char)(v >> bits & 0xFF);
        }
        if (out.size() > kMaxInkBytes) return false;
    }
    return true;
}

// Ink worth keeping: Folio's scribble format, within the size limit.
bool inkOk(const std::string& ink)
{
    return ink.size() >= 6 && ink.size() <= kMaxInkBytes && (ink.compare(0, 4, "SCB2") == 0 || ink.compare(0, 4, "SCB1") == 0);
}
int clampi(long long v, int lo, int hi) { return (int)std::max<long long>(lo, std::min<long long>(hi, v)); }

std::string firstLine(const std::string& s)
{
    std::string t = s.substr(0, s.find('\n'));
    while (!t.empty() && t.back() == ' ') t.pop_back();
    return t;
}

std::string plural(int n, const char* one, const char* many)
{
    return std::to_string(n) + " " + (n == 1 ? one : many);
}
} // namespace

const char* kindName(Kind k)
{
    switch (k) {
    case Kind::Note: return "note";
    case Kind::Contact: return "contact";
    case Kind::Event: return "event";
    case Kind::Task: return "task";
    case Kind::List: return "list";
    default: return "";
    }
}

Kind kindFromName(const std::string& s)
{
    for (Kind k : {Kind::Note, Kind::Contact, Kind::Event, Kind::Task, Kind::List})
        if (s == kindName(k)) return k;
    return Kind::None;
}

bool validDate(int packed, bool yearOptional)
{
    const date::Ymd d = date::unpack(packed);
    if (d.y < (yearOptional ? 0 : 1) || d.y > 9999 || d.m < 1 || d.m > 12 || d.d < 1) return false;
    return d.d <= date::daysInMonth(d.y ? d.y : 2000, d.m);   // year 0: Feb 29 allowed
}

// ------------------------------------------------------------------ JSON
std::string toJson(const Item& it)
{
    mj::ObjWriter o;
    switch (it.kind) {
    case Kind::Note: {
        const Note& n = it.note;
        const bool ink = n.scribble && inkOk(it.ink);
        o.add("id", n.id).add("body", n.body).add("category", n.category).add("pinned", n.pinned)
         .add("modified", n.modified).add("scribble", ink);
        if (ink) o.add("ink", b64(it.ink));
        break;
    }
    case Kind::Contact: {
        const Contact& c = it.contact;
        o.add("id", c.id).add("first", c.first).add("last", c.last).add("company", c.company)
         .add("mobile", c.mobile).add("home", c.home).add("work", c.work).add("email", c.email)
         .add("address", c.address).add("birthday", c.birthday).add("notes", c.notes);
        break;
    }
    case Kind::Event: {
        const Event& e = it.event;
        o.add("id", e.id).add("title", e.title).add("notes", e.notes).add("date", e.date).add("allDay", e.allDay)
         .add("start", e.start).add("end", e.end).add("repeat", e.repeat).add("color", e.color);
        break;
    }
    case Kind::Task: {
        const Task& t = it.task;
        o.add("id", t.id).add("title", t.title).add("notes", t.notes).add("priority", t.priority).add("due", t.due)
         .add("done", t.done).add("doneOn", t.doneOn);
        break;
    }
    case Kind::List: {
        const CheckList& l = it.list;
        std::string items = "[";
        for (size_t i = 0; i < l.items.size(); i++) {
            const listmath::Item& x = l.items[i];
            mj::ObjWriter w;
            w.add("id", x.id).add("text", x.text);
            if (x.qty > 1) w.add("qty", x.qty);
            w.add("done", x.done);
            items += (i ? "," : "") + w.done();
        }
        items += "]";
        o.add("id", l.id).add("name", l.name).add("color", l.color).add("icon", l.icon).add("hideDone", l.hideDone)
         .add("doneCollapsed", l.doneCollapsed).add("used", 0).raw("items", items);
        break;
    }
    default: return "";
    }
    mj::ObjWriter env;
    env.add("folio", "beam").add("v", 1).add("type", kindName(it.kind)).raw("item", o.done());
    return env.done();
}

bool fromJson(const std::string& json, Item& out, std::string* why)
{
    auto fail = [&](const char* m) { if (why) *why = m; return false; };
    if (json.size() > kMaxItemBytes) return fail("too large");
    mj::Value root;
    mj::Limits lim;
    lim.maxBytes = kMaxItemBytes;
    lim.maxElements = 8 * kMaxListItems + 200;   // a full list: 5 values an item
    if (!mj::parse(json, root, lim) || root.type != mj::Value::Obj) return fail("not JSON");
    if (root.str("folio") != "beam") return fail("not a Folio item");
    if (root.num("v", 0) < 1) return fail("bad version");
    const Kind kind = kindFromName(root.str("type"));
    const mj::Value* v = root.get("item");
    if (kind == Kind::None || !v || v->type != mj::Value::Obj) return fail("unknown type");
    out = Item();
    out.kind = kind;
    switch (kind) {
    case Kind::Note:
        out.note.body = v->str("body");
        out.note.category = (int)v->num("category");
        out.note.scribble = v->boolean("scribble");
        if (out.note.scribble && (!unb64(v->str("ink"), out.ink) || !inkOk(out.ink))) return fail("scribble ink");
        break;
    case Kind::Contact: {
        Contact& c = out.contact;
        c.first = v->str("first"); c.last = v->str("last"); c.company = v->str("company");
        c.mobile = v->str("mobile"); c.home = v->str("home"); c.work = v->str("work");
        c.email = v->str("email"); c.address = v->str("address");
        c.birthday = (int)v->num("birthday"); c.notes = v->str("notes");
        break;
    }
    case Kind::Event: {
        Event& e = out.event;
        e.title = v->str("title"); e.notes = v->str("notes");
        e.date = (int)v->num("date"); e.allDay = v->boolean("allDay");
        e.start = (int)v->num("start", 9 * 60); e.end = (int)v->num("end", 10 * 60);
        e.repeat = (int)v->num("repeat"); e.color = (int)v->num("color", 3);
        break;
    }
    case Kind::Task: {
        Task& t = out.task;
        t.title = v->str("title"); t.notes = v->str("notes");
        t.priority = (int)v->num("priority", 3); t.due = (int)v->num("due");
        t.done = v->boolean("done"); t.doneOn = (int)v->num("doneOn");
        break;
    }
    case Kind::List: {
        CheckList& l = out.list;
        l.name = v->str("name"); l.color = (int)v->num("color"); l.icon = (int)v->num("icon");
        l.hideDone = v->boolean("hideDone"); l.doneCollapsed = v->boolean("doneCollapsed");
        const mj::Value* items = v->get("items");
        if (items && items->type == mj::Value::Arr) {
            for (const mj::Value& x : items->arr) {
                if (x.type != mj::Value::Obj) continue;
                if ((int)l.items.size() >= kMaxListItems) break;
                listmath::Item li;
                li.text = x.str("text");
                li.qty = (int)x.num("qty");
                li.done = x.boolean("done");
                l.items.push_back(li);
            }
        }
        break;
    }
    default: break;
    }
    if (!sanitize(out)) return fail("empty");
    return true;
}

// ------------------------------------------------------------- sanitizing
bool sanitize(Item& it)
{
    switch (it.kind) {
    case Kind::Note: {
        Note& n = it.note;
        n.id = 0;
        n.body = block(n.body, kMaxNoteBytes);
        n.category = clampi(n.category, 0, 3);
        n.pinned = false;
        n.modified = 0;
        n.scribble = n.scribble && inkOk(it.ink);
        if (n.scribble) {
            n.body = block(firstLine(n.body), 120);   // a scribble's body is only its title
            return true;
        }
        it.ink.clear();
        return !n.body.empty();
    }
    case Kind::Contact: {
        Contact& c = it.contact;
        c.id = 0;
        c.first = line(c.first, 100); c.last = line(c.last, 100); c.company = line(c.company, 100);
        c.mobile = line(c.mobile, 60); c.home = line(c.home, 60); c.work = line(c.work, 60);
        c.email = line(c.email, 200);
        c.address = block(c.address, 1000);
        c.notes = block(c.notes, 4000);
        if (c.birthday && !validDate(c.birthday, true)) c.birthday = 0;
        return !(c.first.empty() && c.last.empty() && c.company.empty());
    }
    case Kind::Event: {
        Event& e = it.event;
        e.id = 0;
        e.title = line(e.title, 200);
        e.notes = block(e.notes, 4000);
        e.start = clampi(e.start, 0, 24 * 60 - 1);
        e.end = clampi(e.end, e.start, 24 * 60);
        e.repeat = clampi(e.repeat, 0, events::kRepeatCount - 1);
        e.color = clampi(e.color, 0, 5);
        if (e.title.empty()) e.title = "Event";
        return validDate(e.date);
    }
    case Kind::Task: {
        Task& t = it.task;
        t.id = 0;
        t.title = line(t.title, 200);
        t.notes = block(t.notes, 4000);
        t.priority = clampi(t.priority, 1, 5);
        if (t.due && !validDate(t.due)) t.due = 0;
        if (!t.done) t.doneOn = 0;
        if (t.doneOn && !validDate(t.doneOn)) t.doneOn = 0;
        return !t.title.empty();
    }
    case Kind::List: {
        CheckList& l = it.list;
        l.id = 0;
        l.used = 0;
        l.name = line(l.name, 100);
        l.color = clampi(l.color, 0, 7);
        l.icon = clampi(l.icon, 0, listmath::kIcons - 1);
        if (l.items.size() > (size_t)kMaxListItems) l.items.resize(kMaxListItems);
        std::vector<listmath::Item> kept;
        for (listmath::Item x : l.items) {
            x.text = line(x.text, 200);
            x.qty = clampi(x.qty, 0, listmath::kMaxQty);
            if (x.qty == 1) x.qty = 0;
            if (x.text.empty()) continue;
            x.id = (int)kept.size() + 1;
            kept.push_back(x);
        }
        l.items.swap(kept);
        if (l.name.empty() && l.items.empty()) return false;
        if (l.name.empty()) l.name = "List";
        return true;
    }
    default: return false;
    }
}

// ----------------------------------------------------------------- prompt
std::string title(const Item& it)
{
    switch (it.kind) {
    case Kind::Note: {
        const std::string t = firstLine(it.note.body);
        return t.empty() ? (it.note.scribble ? "Scribble" : "Untitled") : line(t, 120);
    }
    case Kind::Contact: {
        const Contact& c = it.contact;
        std::string n = c.first;
        if (!c.last.empty()) n += (n.empty() ? "" : " ") + c.last;
        if (n.empty()) n = c.company;
        return n.empty() ? "No name" : n;
    }
    case Kind::Event: return it.event.title;
    case Kind::Task: return it.task.title;
    case Kind::List: return it.list.name;
    default: return "";
    }
}

std::string summary(const Item& it)
{
    switch (it.kind) {
    case Kind::Note: {
        if (it.note.scribble) return "a scribble (handwritten note)";
        int words = 0;
        bool in = false;
        for (char c : it.note.body) {
            const bool sp = c == ' ' || c == '\n' || c == '\t';
            if (!sp && !in) words++;
            in = !sp;
        }
        return "a note, " + plural(words, "word", "words");
    }
    case Kind::Contact: return it.contact.company.empty() || it.contact.first.empty() ? "a contact"
                                                                                      : "a contact at " + it.contact.company;
    case Kind::Event: {
        const Event& e = it.event;
        std::string s = "an event on " + date::formatShort(e.date);
        if (!e.allDay) {
            char t[16];
            snprintf(t, sizeof t, ", %d:%02d", e.start / 60, e.start % 60);
            s += t;
        }
        if (e.repeat) s += std::string(", repeats ") + (e.repeat == 1 ? "daily" : e.repeat == 2 ? "weekly" : e.repeat == 3 ? "monthly" : "yearly");
        return s;
    }
    case Kind::Task: {
        std::string s = "a to-do";
        if (it.task.due) s += ", due " + date::formatShort(it.task.due);
        return s;
    }
    case Kind::List: return "a list, " + plural((int)it.list.items.size(), "item", "items");
    default: return "";
    }
}

// ---------------------------------------------------------------- bundles
std::string toBundle(const std::vector<Item>& items)
{
    std::string out = "FBN1";
    for (const Item& it : items) {
        const std::string j = toJson(it);
        for (int sh = 24; sh >= 0; sh -= 8) out += (char)(j.size() >> sh & 0xFF);
        out += j;
    }
    return out;
}

bool fromBundle(const std::string& data, std::vector<Item>& out, int* unreadable)
{
    out.clear();
    if (unreadable) *unreadable = 0;
    if (data.size() > kMaxBundleBytes || data.size() < 4 || data.compare(0, 4, "FBN1") != 0) return false;
    size_t at = 4;
    int bad = 0;
    while (at < data.size()) {
        if (data.size() - at < 4) { out.clear(); return false; }
        uint32_t n = 0;
        for (int i = 0; i < 4; i++) n = n << 8 | (uint8_t)data[at + i];
        at += 4;
        if (n == 0 || n > kMaxItemBytes || n > data.size() - at || (int)(out.size()) + bad >= kMaxBundleItems) {
            out.clear();
            return false;
        }
        Item it;
        if (fromJson(data.substr(at, n), it)) out.push_back(std::move(it));
        else bad++;
        at += n;
    }
    if (unreadable) *unreadable = bad;
    return !out.empty();
}

std::string describe(const std::vector<Item>& items)
{
    if (items.empty()) return "nothing";
    if (items.size() == 1) return title(items[0]);
    const Kind k = items[0].kind;
    for (const Item& it : items)
        if (it.kind != k) return plural((int)items.size(), "item", "items");
    switch (k) {
    case Kind::Note: return plural((int)items.size(), "note", "notes");
    case Kind::Contact: return plural((int)items.size(), "contact", "contacts");
    case Kind::Event: return plural((int)items.size(), "event", "events");
    case Kind::Task: return plural((int)items.size(), "to-do", "to-dos");
    case Kind::List: return plural((int)items.size(), "list", "lists");
    default: return plural((int)items.size(), "item", "items");
    }
}

} // namespace beam
