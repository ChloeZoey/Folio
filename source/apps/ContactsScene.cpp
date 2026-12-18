#include "apps/ContactsScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <memory>

#include "apps/DataStores.hpp"
#include "core/App.hpp"
#include "core/Date.hpp"
#include "core/Settings.hpp"
#include "core/Sound.hpp"
#include "apps/BeamScene.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "scenes/DatePickerScene.hpp"
#include "scenes/DialogScene.hpp"
#include "scenes/TextEditScene.hpp"
#include "ui/Gfx.hpp"
#include "ui/Theme.hpp"
#include "ui/Widgets.hpp"

using namespace theme;

namespace {
const u32 kAccentContacts = hex(0x7D4ED3);
constexpr float kFindX = 40, kFindY = 6, kFindW = 186, kFindH = 26;
constexpr float kNewX = 232, kNewW = 82;
constexpr float kListX = 6, kListY = 38, kListW = 290, kListH = 196;
constexpr float kRailX = 298, kRailW = 20;

std::string lowerStr(std::string s)
{
    for (char& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

char firstLetter(const Contact& c)
{
    std::string k = c.sortKey();
    char ch = k.empty() ? '#' : (char)toupper((unsigned char)k[0]);
    return (ch >= 'A' && ch <= 'Z') ? ch : '#';
}

std::string initials(const Contact& c)
{
    std::string s;
    if (!c.first.empty()) s += (char)toupper((unsigned char)c.first[0]);
    if (!c.last.empty()) s += (char)toupper((unsigned char)c.last[0]);
    if (s.empty() && !c.company.empty()) s += (char)toupper((unsigned char)c.company[0]);
    return s.empty() ? "?" : s;
}

std::string age(int birthday)
{
    date::Ymd b = date::unpack(birthday);
    std::string s = date::monthShort(b.m) + std::string(" ") + std::to_string(b.d);
    if (b.y) {
        date::Ymd t = date::unpack(date::today());
        int years = t.y - b.y - ((t.m < b.m || (t.m == b.m && t.d < b.d)) ? 1 : 0);
        s += ", " + std::to_string(b.y) + " (" + std::to_string(years) + ")";
    }
    return s;
}

struct FieldDef {
    const char* label;
    std::string Contact::*member;   // nullptr = birthday
    bool multiline;
};
const FieldDef kFields[] = {
    {"First name", &Contact::first, false}, {"Last name", &Contact::last, false},
    {"Company", &Contact::company, false}, {"Mobile", &Contact::mobile, false},
    {"Home phone", &Contact::home, false}, {"Work phone", &Contact::work, false},
    {"Email", &Contact::email, false}, {"Address", &Contact::address, true},
    {"Birthday", nullptr, false}, {"Notes", &Contact::notes, true},
};
constexpr int kFieldCount = sizeof kFields / sizeof kFields[0];

u32 myCardInk() { return g_dark ? hex(0xC2A8F5) : kAccentContacts; }   // readable on both themes

// A deleted contact is no longer "me" (its id could be given out again).
void forgetMyCard(int id)
{
    if (settings().myCard != id || id == 0) return;
    settings().myCard = 0;
    settings().save();
}
} // namespace

const Contact* myCard()
{
    return settings().myCard ? contacts::find(settings().myCard) : nullptr;
}

void shareMyCard(App& app)
{
    const Contact* c = myCard();
    if (!c) {
        sound::play(Sfx::Error);
        app.toast("First, in Contacts, hold your own contact and choose This is me");
        return;
    }
    beam::Item it;
    it.kind = beam::Kind::Contact;
    it.contact = *c;
    beamui::shareSheet(app, it);
}

void drawAvatar(Gfx& g, const Contact& c, float cx, float cy, float r)
{
    static const u32 kColors[] = {hex(0x7D4ED3), hex(0x2B72D2), hex(0x12A194), hex(0xE07A2E),
                                  hex(0xDB4343), hex(0x5E6E86), hex(0xC94F9B)};
    u32 h = 0;
    for (char ch : c.displayName()) h = h * 31 + (unsigned char)ch;
    const u32 col = kColors[h % 7];
    g.circle(cx, cy + r * 0.06f, r, kShadow);
    g.circle(cx, cy, r, col);
    g.circle(cx, cy - r * 0.25f, r * 0.75f, hex(0xFFFFFF, 0x22));
    const float scale = r / 26.0f;
    g.text(initials(c).c_str(), cx, cy - g.lineHeight(scale) * 0.5f, scale, kWhite, Align::Center);
}

// ============================================================ ContactsScene

ContactsScene::ContactsScene()
{
    list_.setBounds(kListX, kListY, kListW, kListH);
    list_.setRowHeight(38);
    list_.setSelectFirst(true);
    list_.setDpadOnly(true);
    refresh();
}

void ContactsScene::refresh()
{
    rows_.clear();
    const std::string f = lowerStr(filter_);
    auto& all = contacts::all();
    for (int i = 0; i < (int)all.size(); i++) {
        const Contact& c = all[i];
        if (!f.empty()) {
            std::string hay = lowerStr(c.displayName() + " " + c.company + " " + c.email + " " + c.mobile + " " + c.home + " " + c.work);
            if (hay.find(f) == std::string::npos) continue;
        }
        rows_.push_back(i);
    }
    list_.setCount((int)rows_.size());
}

int ContactsScene::selectedIndex() const
{
    if (rows_.empty()) return -1;
    return rows_[std::min(list_.selected(), (int)rows_.size() - 1)];
}

void ContactsScene::menu(App& app)
{
    // The selected contact's actions, sharing my card, then import/export.
    const int sel = selectedIndex();
    const int id = sel >= 0 ? contacts::all()[sel].id : -1;
    const Contact* me = myCard();
    std::vector<std::string> opts;
    if (id >= 0) {
        opts.push_back("Edit");
        opts.push_back("Share\u2026");
        opts.push_back(me && me->id == id ? "This isn't me" : "This is me");
        opts.push_back("!Delete");
    }
    if (me && me->id != id) opts.push_back("Share my card");
    const int base = (int)opts.size();
    opts.push_back("Export all to contacts.vcf");
    opts.push_back("Import from contacts.vcf");
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>(id >= 0 ? contacts::all()[sel].displayName() : "Contacts", opts,
        [this, id, base, opts](App& a, int choice) {
            if (choice < 0) return;
            const std::string& o = opts[choice];
            if (o == "Edit") { a.push(std::make_unique<ContactEditScene>(id, false)); return; }
            if (o == "Share\u2026") {
                if (Contact* c = contacts::find(id)) {
                    beam::Item it;
                    it.kind = beam::Kind::Contact;
                    it.contact = *c;
                    beamui::shareSheet(a, it);
                }
                return;
            }
            if (o == "Share my card") { shareMyCard(a); return; }
            if (o == "This is me" || o == "This isn't me") {
                const bool mine = o == "This is me";
                settings().myCard = mine ? id : 0;
                settings().save();
                sound::play(Sfx::Toggle);
                a.toast(mine ? "This is your card now" : "No card is yours now");
                return;
            }
            if (o == "!Delete") {
                Contact* c = contacts::find(id);
                if (!c) return;
                a.push(std::make_unique<DialogScene>("Delete contact?", c->displayName() + " will be removed.",
                    "Delete", "Cancel", [this, id](App&, bool ok) {
                        if (!ok) return;
                        auto& v = contacts::all();
                        v.erase(std::remove_if(v.begin(), v.end(), [id](const Contact& x) { return x.id == id; }), v.end());
                        forgetMyCard(id);
                        contacts::save();
                        refresh();
                    }, true));
                return;
            }
            int n = 0;
            char msg[80];
            bool ok = false;
            if (choice - base == 0) {
                a.runBusy("Exporting contacts", [&](const Progress& p) { ok = contacts::exportVcf(&n, p); });
                snprintf(msg, sizeof msg, ok ? "Exported %d contacts" : "Export failed", n);
            } else {
                a.runBusy("Importing contacts", [&](const Progress& p) { ok = contacts::importVcf(&n, p); });
                snprintf(msg, sizeof msg, ok ? "Imported %d new contacts" : "No contacts.vcf found", n);
                refresh();
            }
            a.toast(msg);
        }));
}

void ContactsScene::update(App& app, const Input& in, float dt)
{
    const bool backTap = back_.update(in);
    // A-Z rail: drag to jump.
    railLetter_ = -1;
    if (in.touching && in.startedIn(kRailX, kListY, kRailW, kListH)) {
        int letter = std::clamp((int)((in.y - kListY) / (kListH / 26)), 0, 25);
        railLetter_ = letter;
        auto& all = contacts::all();
        for (int i = 0; i < (int)rows_.size(); i++) {
            if (firstLetter(all[rows_[i]]) >= 'A' + letter) {
                if (list_.selected() != i) sound::play(Sfx::Tap);
                list_.setSelected(i);
                break;
            }
        }
    }

    int picked = list_.update(in, dt);
    card_.update(dt);
    if (picked >= 0 && picked < (int)rows_.size()) {
        sound::play(Sfx::Open);
        app.push(std::make_unique<ContactEditScene>(contacts::all()[rows_[picked]].id, false));
        return;
    }

    held_ = in.holdingIn(kFindX, kFindY, kFindW, kFindH) ? 0 : in.holdingIn(kNewX, kFindY, kNewW, kFindH) ? 1 : -1;
    if (in.tappedIn(kFindX, kFindY, kFindW, kFindH) || in.pressed(KEY_SELECT)) {
        sound::play(Sfx::Open);
        app.push(std::make_unique<TextEditScene>("Find contact", filter_, TextEditScene::SingleLine, 40,
            [this](App&, bool saved, const std::string& text) {
                if (!saved) return;
                filter_ = text;
                list_.setSelected(0);
                refresh();
            }));
        return;
    }
    if (in.pressed(KEY_X) || in.tappedIn(kNewX, kFindY, kNewW, kFindH)) {
        Contact c;
        c.id = contacts::newId();
        contacts::all().push_back(c);
        sound::play(Sfx::Open);
        app.push(std::make_unique<ContactEditScene>(c.id, true));
        return;
    }
    if (list_.longPressed() >= 0 || in.pressed(KEY_Y)) {
        menu(app);
        return;
    }
    if ((in.pressed(KEY_B) || backTap)) {
        if (!filter_.empty()) {   // B clears a search first
            filter_.clear();
            refresh();
            sound::play(Sfx::Close);
            return;
        }
        sound::play(Sfx::Close);
        app.pop();
    }
}

void ContactsScene::drawTop(Gfx& g)
{
    const int sel = selectedIndex();
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 28, 372, 204);
    if (sel < 0) {
        g.setDepth(depth::kContent);
        g.text(filter_.empty() ? "No contacts yet" : "No matches", 200, 110, 0.65f, kInkSoft, Align::Center);
        g.text(filter_.empty() ? "Press  or tap + New" : "Press  to clear the search", 200, 140, 0.45f, kInkSoft, Align::Center);
        return;
    }
    const Contact& c = contacts::all()[sel];
    card_.follow(c.id);
    g.setDepth((depth::kContent + depth::kHero) * 0.5f);
    drawAvatar(g, c, 62, 76, 32);
    g.setDepth(depth::kContent);
    g.textFit(c.displayName().c_str(), 108, 46, 266, 0.85f, kInk);
    if (!c.company.empty() && c.company != c.displayName()) g.textFit(c.company.c_str(), 108, 78, 266, 0.5f, kInkSoft);
    if (c.id == settings().myCard) {   // a small "My card" tag, under the name or the company
        const float ty = !c.company.empty() && c.company != c.displayName() ? 96 : 80;
        g.roundRect(108, ty, 62, 16, 8, fade(kAccentContacts, g_dark ? 0.35f : 0.18f));
        g.text("My card", 139, ty + 1, 0.4f, myCardInk(), Align::Center);
    }

    struct Line { const char* label; std::string value; };
    std::vector<Line> lines;
    if (!c.mobile.empty()) lines.push_back({"mobile", c.mobile});
    if (!c.home.empty()) lines.push_back({"home", c.home});
    if (!c.work.empty()) lines.push_back({"work", c.work});
    if (!c.email.empty()) lines.push_back({"email", c.email});
    if (c.birthday) lines.push_back({"birthday", age(c.birthday)});
    if (!c.address.empty()) lines.push_back({"address", c.address});
    if (!c.notes.empty()) lines.push_back({"notes", c.notes});
    // Long values wrap; the Circle Pad scrolls the card when it overflows.
    float y = card_.begin(g, 26, 112, 352, 116) + 6;
    for (const Line& l : lines) {
        g.text(l.label, 98, y + 2, 0.42f, kAccentContacts, Align::Right);
        const float bottom = card_.text(g, l.value, 108, y, 262, 0.5f, kInk);
        y = std::max(y + 18, bottom + 3);
    }
    card_.end(g, y);
    if (lines.empty()) g.text("Tap the contact to add details", 200, 150, 0.45f, kInkSoft, Align::Center);
}

void ContactsScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    std::string find = filter_.empty() ? "Find..." : "\"" + filter_ + "\"";
    const u32 findBg = held_ == 0 ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0xE8));
    g.roundRect(kFindX, kFindY, kFindW, kFindH, 13, findBg);
    drawIcon(g, IconId::Find, kFindX + 16, kFindY + 13, 16, kInkSoft, withAlpha(findBg, 0xFF));
    g.textFit(find.c_str(), kFindX + 30, kFindY + 5, kFindW - 40, 0.5f, filter_.empty() ? kInkSoft : kInk);
    drawChip(g, kNewX, kFindY, kNewW, kFindH, "+ New", true, held_ == 1, kAccentContacts);

    if (rows_.empty()) {
        drawEmptyState(g, 150, kListY + kListH * 0.5f, filter_.empty() ? "No contacts" : "No matches",
                       filter_.empty() ? "Tap + New to add someone" : nullptr);
    } else {
        auto& all = contacts::all();
        const int pressed = list_.pressedRow();
        list_.draw(g, [&](Gfx& g, int i, float x, float y, float w, float h, bool sel) {
            const Contact& c = all[rows_[i]];
            // Letter header when the initial changes
            const bool header = i == 0 || firstLetter(all[rows_[i - 1]]) != firstLetter(c);
            g.roundRect(x + 2, y + 2, w - 10, h - 4, 10,
                        sel ? ui(hex(0xFFFFFF, 0xF0)) : (i == pressed ? ui(hex(0xFFFFFF, 0xC0)) : ui(hex(0xFFFFFF, 0x80))));
            drawAvatar(g, c, x + 22, y + h * 0.5f, 13);
            const bool mine = c.id == settings().myCard;
            const std::string sub = mine ? "My card"
                                  : !c.company.empty() && c.company != c.displayName() ? c.company
                                  : !c.mobile.empty() ? c.mobile : c.email;
            // Text stops short of the letter header at the right (or the card's edge).
            const float textW = (header ? w - 32 : w - 14) - 42;
            g.textFit(c.displayName().c_str(), x + 42, sub.empty() ? y + 10 : y + 3, textW, 0.52f, kInk);
            if (!sub.empty()) g.textFit(sub.c_str(), x + 42, y + 20, textW, 0.4f, mine ? myCardInk() : kInkSoft);
            if (header) {
                char l[2] = {firstLetter(c), 0};
                g.text(l, x + w - 18, y + 10, 0.5f, fade(kAccentContacts, 0.6f), Align::Right);
            }
        });
    }

    // A-Z rail
    g.roundRect(kRailX, kListY, kRailW, kListH, 9, ui(hex(0xFFFFFF, railLetter_ >= 0 ? 0xD0 : 0x60)));
    for (int i = 0; i < 26; i++) {
        char l[2] = {(char)('A' + i), 0};
        const float y = kListY + i * (kListH / 26);
        g.text(l, kRailX + kRailW * 0.5f, y, 0.3f, i == railLetter_ ? kAccentContacts : kInkSoft, Align::Center);
    }
    if (railLetter_ >= 0) {   // big letter bubble while dragging
        char l[2] = {(char)('A' + railLetter_), 0};
        g.roundRect(120, 90, 60, 60, 14, fade(kAccentContacts, 0.9f));
        g.text(l, 150, 120 - g.lineHeight(1.2f) * 0.5f, 1.2f, kWhite, Align::Center);
    }
}

// ========================================================= ContactEditScene

ContactEditScene::ContactEditScene(int contactId, bool isNew) : id_(contactId), isNew_(isNew)
{
    fields_.setBounds(6, 6, 308, 190);
    fields_.setRowHeight(38);
    fields_.setCount(kFieldCount);
}

void ContactEditScene::close(App& app)
{
    // Discard a brand-new contact that was left empty.
    Contact* c = contacts::find(id_);
    if (c && c->first.empty() && c->last.empty() && c->company.empty() && c->mobile.empty() &&
        c->home.empty() && c->work.empty() && c->email.empty()) {
        auto& v = contacts::all();
        const int id = id_;
        v.erase(std::remove_if(v.begin(), v.end(), [id](const Contact& x) { return x.id == id; }), v.end());
        forgetMyCard(id);
    }
    contacts::save();
    sound::play(Sfx::Close);
    app.pop();
}

void ContactEditScene::editField(App& app, int f)
{
    Contact* c = contacts::find(id_);
    if (!c) return;
    const int id = id_;
    sound::play(Sfx::Open);
    if (!kFields[f].member) {
        app.push(std::make_unique<DatePickerScene>("Birthday", c->birthday ? c->birthday : date::pack(1990, 1, 1), true,
            [id](App&, int d) {
                if (Contact* x = contacts::find(id); x && d >= 0) x->birthday = d;
            }));
        return;
    }
    auto member = kFields[f].member;
    app.push(std::make_unique<TextEditScene>(kFields[f].label, (*c).*member,
        kFields[f].multiline ? TextEditScene::MultiLine : TextEditScene::SingleLine, kFields[f].multiline ? 500 : 60,
        [id, member](App&, bool saved, const std::string& text) {
            if (Contact* x = contacts::find(id); x && saved) (*x).*member = text;
        }));
}

void ContactEditScene::update(App& app, const Input& in, float dt)
{
    int picked = fields_.update(in, dt);
    if (picked >= 0) {
        editField(app, picked);
        return;
    }
    held_ = in.holdingIn(8, 202, 96, 32) ? 0 : in.holdingIn(216, 202, 96, 32) ? 1 : -1;
    if (!isNew_ && (in.pressed(KEY_Y) || in.tappedIn(8, 202, 96, 32))) {
        const int id = id_;
        Contact* c = contacts::find(id_);
        sound::play(Sfx::Open);
        app.push(std::make_unique<DialogScene>("Delete contact?", c ? c->displayName() + " will be removed." : "",
            "Delete", "Cancel", [id](App& a, bool ok) {
                if (!ok) return;
                auto& v = contacts::all();
                v.erase(std::remove_if(v.begin(), v.end(), [id](const Contact& x) { return x.id == id; }), v.end());
                forgetMyCard(id);
                contacts::save();
                a.pop();
            }, true));
        return;
    }
    if (in.pressed(KEY_B) || in.tappedIn(216, 202, 96, 32)) close(app);
}

void ContactEditScene::drawTop(Gfx& g)
{
    const Contact* c = contacts::find(id_);
    if (!c) return;
    g.setDepth((depth::kContent + depth::kHero) * 0.5f);
    drawAvatar(g, *c, 200, 80, 40);
    g.setDepth(depth::kContent);
    g.textFit(c->displayName().c_str(), 200, 130, 360, 0.85f, kInk, Align::Center);
    g.text("Tap a field below to edit it", 200, 170, 0.45f, kInkSoft, Align::Center);
    g.text(isNew_ ? "\uE000 Edit field   \uE001 Done" : "\uE000 Edit field   \uE003 Delete   \uE001 Done",
           200, 196, 0.42f, kInkSoft, Align::Center);
}

void ContactEditScene::drawBottom(Gfx& g)
{
    const Contact* c = contacts::find(id_);
    if (!c) return;
    const int pressed = fields_.pressedRow();
    fields_.draw(g, [&](Gfx& g, int i, float x, float y, float w, float h, bool sel) {
        g.roundRect(x + 2, y + 2, w - 10, h - 4, 9,
                    sel ? ui(hex(0xFFFFFF, 0xF0)) : (i == pressed ? ui(hex(0xDCE6EF)) : ui(hex(0xFFFFFF, 0x90))));
        g.text(kFields[i].label, x + 12, y + 3, 0.38f, kAccentContacts);
        std::string v = kFields[i].member ? (*c).*kFields[i].member : (c->birthday ? age(c->birthday) : "");
        std::replace(v.begin(), v.end(), '\n', ',');
        g.textFit(v.empty() ? "Add" : v.c_str(), x + 12, y + 17, w - 32, 0.5f, v.empty() ? fade(kInkSoft, 0.6f) : kInk);
    });
    if (!isNew_) drawButton(g, 8, 202, 96, 32, "Delete", held_ == 0, kDanger);
    drawButton(g, 216, 202, 96, 32, "Done", held_ == 1, kAccentContacts);
}
