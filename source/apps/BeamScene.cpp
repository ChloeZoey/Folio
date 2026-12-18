#include "apps/BeamScene.hpp"

#include <3ds.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "apps/AppRegistry.hpp"
#include "apps/DataStores.hpp"
#include "apps/ListStore.hpp"
#include "beam/FolioLink.hpp"
#include "beam/PalmFormats.hpp"
#include "core/App.hpp"
#include "core/Clock.hpp"
#include "core/Date.hpp"
#include "core/DebugOpen.hpp"
#include "core/Input.hpp"
#include "core/PrivateStore.hpp"
#include "core/Settings.hpp"
#include "core/Sound.hpp"
#include "qr/QrShare.hpp"
#include "scenes/ActionSheetScene.hpp"
#include "ui/Gfx.hpp"
#include "ui/Focus.hpp"
#include "ui/Icons.hpp"
#include "ui/Segment.hpp"
#include "ui/Theme.hpp"

using namespace theme;
using beam::Kind;
using beam::Transport;

namespace {
const u32 kBeamTop = hex(0xFF9478), kBeamBottom = hex(0xE2553A);
u32 accent() { return g_dark ? kBeamTop : kBeamBottom; }

const char* const kWays[] = {"Nearby 3DS (wireless)", "Infrared (3DS)", "Infrared (Palm) · experimental"};

std::string quoted(const std::string& s) { return "“" + s + "”"; }

std::string hm(int minutes)
{
    char b[16];
    rtc::formatHM(b, sizeof b, minutes / 60, minutes % 60, settings().use24h);
    return b;
}

std::string transportName(Transport t)
{
    return t == Transport::Wireless ? "Nearby 3DS" : t == Transport::Infrared ? "Infrared" : "Palm";
}

// A demo list for screenshots.
beam::Item demoList()
{
    beam::Item it;
    it.kind = Kind::List;
    it.list.name = "Groceries";
    it.list.icon = listmath::IconCart;
    it.list.color = 1;
    const char* const things[] = {"Eggs", "Oat milk", "Basil", "Lemons", "The good bread", "Coffee beans",
                                  "Apples", "Parmesan", "Rice", "Tomatoes", "Yogurt", "Dark chocolate"};
    int qty[] = {12, 2, 0, 3, 0, 0, 6, 0, 0, 4, 0, 0};
    for (int i = 0; i < 12; i++) {
        listmath::Item x;
        x.id = i + 1;
        x.text = things[i];
        x.qty = qty[i];
        it.list.items.push_back(x);
    }
    return it;
}
} // namespace

// ================================================================ helpers
namespace {
// A scribble's ink goes along. Empty if it can't (`why` says so).
bool loadInk(beam::Item& item, const char** why)
{
    if (item.kind != Kind::Note || !item.note.scribble || !item.ink.empty()) return true;
    std::string ink;
    if (secure::read(datastores::scribbleFile(item.note.id), ink) != secure::Read::Ok) { *why = "Couldn't read the scribble"; return false; }
    if (ink.size() > beam::kMaxInkBytes) { *why = "This scribble is too detailed to beam"; return false; }
    if (ink.size() < 8) { *why = "This scribble is empty"; return false; }
    item.ink = std::move(ink);
    return true;
}

Transport wayAt(int choice)
{
    return choice == 0 ? Transport::Wireless : choice == 1 ? Transport::Infrared : Transport::Palm;
}

// What a QR code of the item holds; false for a scribble (no text).
bool qrItem(const beam::Item& it, qrshare::ShareItem& out)
{
    switch (it.kind) {
    case Kind::Note: if (it.note.scribble) return false; out = qrshare::fromNote(it.note); return true;
    case Kind::Contact: out = qrshare::fromContact(it.contact); return true;
    case Kind::Event: out = qrshare::fromEvent(it.event); return true;
    case Kind::Task: out = qrshare::fromTask(it.task); return true;
    case Kind::List: out = qrshare::fromList(it.list); return true;
    default: return false;
    }
}

void waysSheet(App& app, const beam::Item& original, bool withQr)
{
    beam::Item item = original;
    const char* why = nullptr;
    if (!loadInk(item, &why)) {
        sound::play(Sfx::Error);
        app.toast(why);
        return;
    }
    std::vector<std::string> opts{kWays[0], kWays[1], kWays[2]};
    const bool qr = withQr && item.kind != Kind::None && !(item.kind == Kind::Note && item.note.scribble);
    if (qr) opts.push_back("Show as QR code");
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>((withQr ? "Share " : "Beam ") + quoted(beam::title(item)), opts,
        [item](App& a, int choice) {
            if (choice < 0) return;
            if (choice == 3) {   // made again here: the sheet's copy is only the item
                qrshare::ShareItem s;
                if (qrItem(item, s)) qrshare::show(a, std::move(s));
                return;
            }
            a.push(std::make_unique<BeamSessionScene>(true, wayAt(choice), std::vector<beam::Item>{item}));
        }));
}
} // namespace

namespace beamui {

void shareSheet(App& app, const beam::Item& item) { waysSheet(app, item, true); }
void sendSheet(App& app, const beam::Item& item) { waysSheet(app, item, false); }

void sendSheet(App& app, std::vector<beam::Item> items, const std::string& what)
{
    if (items.size() == 1) { sendSheet(app, items[0]); return; }
    int skipped = 0;   // scribbles whose ink can't go
    for (size_t i = 0; i < items.size();) {
        const char* why = nullptr;
        if (loadInk(items[i], &why)) i++;
        else { items.erase(items.begin() + i); skipped++; }
    }
    char msg[96];
    if (items.empty()) {
        sound::play(Sfx::Error);
        app.toast("Nothing here can be beamed");
        return;
    }
    if ((int)items.size() > beam::kMaxBundleItems) {
        sound::play(Sfx::Error);
        snprintf(msg, sizeof msg, "Too many at once: %d (at most %d)", (int)items.size(), beam::kMaxBundleItems);
        app.toast(msg);
        return;
    }
    const size_t bytes = beam::toBundle(items).size();
    if (bytes > beam::kMaxBundleBytes) {
        sound::play(Sfx::Error);
        snprintf(msg, sizeof msg, "Too much to beam at once: %u KB (at most %u KB)", (unsigned)(bytes / 1024),
                 (unsigned)(beam::kMaxBundleBytes / 1024));
        app.toast(msg);
        return;
    }
    std::string note;
    if (skipped) note = std::to_string(skipped) + (skipped == 1 ? " scribble couldn't be read and stays here." : " scribbles couldn't be read and stay here.");
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>("Beam " + beam::describe(items) + " · " + what,
        std::vector<std::string>{kWays[0], kWays[1], kWays[2]}, [items, what, note](App& a, int choice) {
            if (choice < 0) return;
            const Transport t = wayAt(choice);
            if (t != Transport::Palm) {
                a.push(std::make_unique<BeamSessionScene>(true, t, items, BeamSessionScene::Demo::None, what, note));
                return;
            }
            // A Palm takes them as one object, the way it beams a category;
            // drawings go to its Note Pad one at a time.
            std::vector<beam::Item> palmItems;
            int drawings = 0;
            for (const beam::Item& it : items) {
                if (it.kind == Kind::Note && it.note.scribble) drawings++;
                else palmItems.push_back(it);
            }
            beam::obex::Object probe;
            if (palmItems.empty()) {
                sound::play(Sfx::Error);
                a.toast("A Palm takes scribbles one at a time: beam each from Notes");
                return;
            }
            if (!beam::palm::toCategoryObject(palmItems, what, probe)) {
                sound::play(Sfx::Error);
                char m[96];
                snprintf(m, sizeof m, "Too much for one beam to a Palm (at most %d items, %u KB)", beam::palm::kMaxItemsPerObject,
                         (unsigned)(beam::kMaxItemBytes / 1024));
                a.toast(m);
                return;
            }
            std::string n = note;
            if (drawings)
                n += std::string(n.empty() ? "" : " ") + std::to_string(drawings) +
                     (drawings == 1 ? " scribble stays here" : " scribbles stay here") + ": a Palm takes them one at a time.";
            a.push(std::make_unique<BeamSessionScene>(true, t, palmItems, BeamSessionScene::Demo::None, what, n));
        }));
}

void receiveSheet(App& app)
{
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>("Receive from",
        std::vector<std::string>{kWays[0], kWays[1], kWays[2]}, [](App& a, int choice) {
            if (choice < 0) return;
            a.push(std::make_unique<BeamSessionScene>(false, wayAt(choice)));
        }));
}

const char* store(const beam::Item& item)
{
    switch (item.kind) {
    case Kind::Note: {
        Note n = item.note;
        n.id = notes::newId();
        n.modified = (long long)rtc::nowMs();
        n.pinned = false;
        n.scribble = n.scribble && !item.ink.empty();
        if (n.scribble && !secure::write(datastores::scribbleFile(n.id), item.ink)) return nullptr;
        notes::all().push_back(n);
        notes::save();
        return "Notes";
    }
    case Kind::Contact: {
        Contact c = item.contact;
        c.id = contacts::newId();
        contacts::all().push_back(c);
        contacts::save();
        return "Contacts";
    }
    case Kind::Event: {
        Event e = item.event;
        e.id = events::newId();
        events::all().push_back(e);
        events::save();
        return "Calendar";
    }
    case Kind::Task: {
        Task t = item.task;
        t.id = todos::newId();
        todos::all().push_back(t);
        todos::save();
        return "To-Do";
    }
    case Kind::List: {
        CheckList l = item.list;
        l.id = lists::newId();
        l.used = 0;
        lists::all().push_back(l);
        lists::save();
        return "Lists";
    }
    default: return "";
    }
}

void debugOpen(App& app)
{
    // Several contacts (the demo data), for the "several together" screens.
    auto people = []() {
        std::vector<beam::Item> v;
        for (const Contact& c : contacts::all()) {
            beam::Item it;
            it.kind = Kind::Contact;
            it.contact = c;
            v.push_back(it);
        }
        return v;
    };
    app.push(std::make_unique<BeamScene>());
    if (debugFlag("/sheet")) {
        shareSheet(app, demoList());
    } else if (debugFlag("/manysheet")) {
        sendSheet(app, people(), "All contacts");
    } else if (debugFlag("/picknotes")) {
        app.push(std::make_unique<BeamPickScene>(Kind::Note));
    } else if (debugFlag("/pick")) {
        app.push(std::make_unique<BeamPickScene>(Kind::Contact));
    } else if (debugFlag("/udssend")) {
        app.push(std::make_unique<BeamSessionScene>(true, Transport::Wireless, std::vector<beam::Item>{demoList()},
                                                    BeamSessionScene::Demo::Sending));
    } else if (debugFlag("/sendmany")) {
        app.push(std::make_unique<BeamSessionScene>(true, Transport::Wireless, people(), BeamSessionScene::Demo::Sending,
                                                    "All contacts"));
    } else if (debugFlag("/code")) {
        app.push(std::make_unique<BeamSessionScene>(false, Transport::Wireless, std::vector<beam::Item>{}, BeamSessionScene::Demo::Code));
    } else if (debugFlag("/wait")) {
        app.push(std::make_unique<BeamSessionScene>(false, Transport::Infrared, std::vector<beam::Item>{}, BeamSessionScene::Demo::Waiting));
    } else if (debugFlag("/acceptmany")) {
        auto v = people();
        for (int i = 0; i < 14; i++) {   // enough to need "and N more"
            beam::Item it;
            it.kind = Kind::Contact;
            it.contact.first = "Guest";
            it.contact.last = std::to_string(i + 1);
            v.push_back(it);
        }
        app.push(std::make_unique<BeamSessionScene>(false, Transport::Wireless, v, BeamSessionScene::Demo::Accept));
    } else if (debugFlag("/accept")) {
        app.push(std::make_unique<BeamSessionScene>(false, Transport::Wireless, std::vector<beam::Item>{demoList()},
                                                    BeamSessionScene::Demo::Accept));
    } else if (debugFlag("/ir")) {
        app.push(std::make_unique<BeamSessionScene>(true, Transport::Infrared, std::vector<beam::Item>{demoList()},
                                                    BeamSessionScene::Demo::Waiting));
    } else if (debugFlag("/palm")) {
        beam::Item c;
        c.kind = Kind::Contact;
        c.contact.first = "Ada";
        c.contact.last = "Lovelace";
        // "/palm/real": a real attempt (on an emulator it fails: the Retry screen).
        app.push(std::make_unique<BeamSessionScene>(true, Transport::Palm, std::vector<beam::Item>{c},
                                                    debugFlag("/real") ? BeamSessionScene::Demo::None
                                                                       : BeamSessionScene::Demo::Waiting));
    }
}

} // namespace beamui

// ==================================================================== hub
namespace {
constexpr float kBtnX = 24, kBtnW = 272, kBtnH = 54, kRecvY = 52, kSendY = 118;
} // namespace

void BeamScene::pickKind(App& app)
{
    sound::play(Sfx::Open);
    app.push(std::make_unique<ActionSheetScene>("Send what?",
        std::vector<std::string>{"Notes", "Contacts", "Events", "To-dos", "Lists"}, [](App& a, int choice) {
            if (choice < 0) return;
            const Kind k[] = {Kind::Note, Kind::Contact, Kind::Event, Kind::Task, Kind::List};
            a.push(std::make_unique<BeamPickScene>(k[choice]));
        }));
}

void BeamScene::update(App& app, const Input& in, float)
{
    const bool backTap = back_.update(in);
    held_ = in.holdingIn(kBtnX, kRecvY, kBtnW, kBtnH) ? 0 : in.holdingIn(kBtnX, kSendY, kBtnW, kBtnH) ? 1 : -1;
    if (in.pressed(KEY_A) || in.tappedIn(kBtnX, kRecvY, kBtnW, kBtnH)) beamui::receiveSheet(app);
    else if (in.pressed(KEY_X) || in.tappedIn(kBtnX, kSendY, kBtnW, kBtnH)) pickKind(app);
    else if (in.pressed(KEY_B) || backTap) {
        sound::play(Sfx::Close);
        app.pop();
    }
}

void BeamScene::drawTop(Gfx& g)
{
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 28, 372, 204);
    g.setDepth(depth::kContent);
    drawAppTile(g, IconId::Beam, 32, 42, 46, kBeamTop, kBeamBottom);
    g.text("Beam", 92, 40, 0.75f, kInk);
    g.textWrapped("Send a note, contact, event, to-do or list (or a whole group of them) to someone nearby, "
                  "or receive them. You see everything that arrives before it's added.", 92, 62, 0.45f, kInkSoft, 280);
    struct Way { const char* head; const char* body; };
    const Way ways[] = {
        {"Nearby 3DS", "Local wireless. The sender's screen shows a code to type."},
        {"Infrared (3DS)", "Hold the backs of the two consoles close together."},
        {"Infrared (Palm)", "Experimental: beam with a Palm Pilot. Needs a real Palm to test."},
    };
    float y = 120;
    for (int i = 0; i < 3; i++) {
        g.circle(42, y + 11, 11, fade(accent(), 0.18f));
        drawIcon(g, i == 0 ? IconId::Transfer : IconId::Beam, 42, y + 11, 15, accent(), kBgTop0);
        g.text(ways[i].head, 62, y, 0.5f, kInk);
        g.textFit(ways[i].body, 62, y + 16, 310, 0.4f, i == 2 ? kInkSoft : kInkSoft);
        y += 36;
    }
}

void BeamScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    g.text("Beam", 160, 10, 0.55f, kInk, Align::Center);
    drawButton(g, kBtnX, kRecvY, kBtnW, kBtnH, "Receive", held_ == 0, kBeamBottom);
    drawButton(g, kBtnX, kSendY, kBtnW, kBtnH, "Send…", held_ == 1, kAccentDeep);
    g.textWrapped("To send from an app, hold an item (or press ) and choose Share…", 24, 184, 0.45f, kInkSoft, 272);
    drawHints(g, " Receive    Send    Back");
}

// ============================================================== the picker
BeamPickScene::BeamPickScene(Kind kind) : kind_(kind)
{
    switch (kind) {
    case Kind::Note: {
        for (int i = 0; i < (int)notes::all().size(); i++) rows_.push_back(i);
        std::stable_sort(rows_.begin(), rows_.end(), [](int a, int b) { return notes::all()[a].modified > notes::all()[b].modified; });
        if (rows_.size() >= 2) groups_.push_back({"All notes", rows_});
        const auto& cats = notes::categories();
        for (int c = 0; c < (int)cats.size(); c++) {
            Group g{"Notes in " + cats[c], {}};
            for (int i : rows_) if (notes::all()[i].category == c) g.members.push_back(i);
            if (!g.members.empty() && g.members.size() < rows_.size()) groups_.push_back(g);
        }
        break;
    }
    case Kind::Contact:
        for (int i = 0; i < (int)contacts::all().size(); i++) rows_.push_back(i);
        if (rows_.size() >= 2) groups_.push_back({"All contacts", rows_});
        break;
    case Kind::Event: {
        for (int i = 0; i < (int)events::all().size(); i++) rows_.push_back(i);
        const int today = date::today();
        auto past = [&](int i) { const Event& e = events::all()[i]; return e.date < today && !e.repeat; };
        std::stable_sort(rows_.begin(), rows_.end(), [&](int a, int b) {   // coming up first, then the past
            const Event& x = events::all()[a];
            const Event& y = events::all()[b];
            const bool px = past(a), py = past(b);
            if (px != py) return !px;
            return px ? x.date > y.date : x.date < y.date;
        });
        Group soon{"Coming up", {}};
        for (int i : rows_) if (!past(i)) soon.members.push_back(i);
        if (rows_.size() >= 2) groups_.push_back({"All events", rows_});
        if (!soon.members.empty() && soon.members.size() < rows_.size()) groups_.push_back(soon);
        break;
    }
    case Kind::Task: {
        for (int g : {todos::Today, todos::Upcoming, todos::Someday, todos::Done})
            for (int i : todos::inGroup((todos::Group)g)) rows_.push_back(i);
        Group open{"To-dos not done", {}};
        for (int i : rows_) if (!todos::all()[i].done) open.members.push_back(i);
        if (rows_.size() >= 2) groups_.push_back({"All to-dos", rows_});
        if (open.members.size() >= 2 && open.members.size() < rows_.size()) groups_.push_back(open);
        break;
    }
    case Kind::List:
        for (int i = 0; i < (int)lists::all().size(); i++) rows_.push_back(i);
        if (rows_.size() >= 2) groups_.push_back({"All lists", rows_});
        break;
    default: break;
    }
    list_.setBounds(0, 38, 320, 180);
    list_.setRowHeight(40);
    list_.setCount((int)(groups_.size() + rows_.size()));
    list_.setSelectFirst(true);
}

beam::Item BeamPickScene::itemAt(int i) const
{
    beam::Item it;
    it.kind = kind_;
    switch (kind_) {
    case Kind::Note: it.note = notes::all()[i]; break;
    case Kind::Contact: it.contact = contacts::all()[i]; break;
    case Kind::Event: it.event = events::all()[i]; break;
    case Kind::Task: it.task = todos::all()[i]; break;
    case Kind::List: it.list = lists::all()[i]; break;
    default: break;
    }
    return it;
}

std::vector<beam::Item> BeamPickScene::groupItems(const Group& g) const
{
    std::vector<beam::Item> v;
    v.reserve(g.members.size());
    for (int i : g.members) v.push_back(itemAt(i));
    return v;
}

// "12 contacts, sent together", or why they can't be.
std::string BeamPickScene::groupLine(const Group& g) const
{
    const int n = (int)g.members.size();
    std::string what;
    switch (kind_) {
    case Kind::Note: {
        int drawings = 0;
        for (int i : g.members) drawings += notes::all()[i].scribble ? 1 : 0;
        what = std::to_string(n) + (n == 1 ? " note" : " notes");
        if (drawings) what += drawings == n ? (n == 1 ? ", a scribble" : ", all scribbles")
                                            : ", " + std::to_string(drawings) + (drawings == 1 ? " scribble" : " scribbles");
        break;
    }
    case Kind::Contact: what = std::to_string(n) + (n == 1 ? " contact" : " contacts"); break;
    case Kind::Event: what = std::to_string(n) + (n == 1 ? " event" : " events"); break;
    case Kind::Task: what = std::to_string(n) + (n == 1 ? " to-do" : " to-dos"); break;
    case Kind::List: what = std::to_string(n) + (n == 1 ? " list" : " lists"); break;
    default: break;
    }
    if (n > beam::kMaxBundleItems) return what + ": too many at once (" + std::to_string(beam::kMaxBundleItems) + " at most)";
    return what + ", sent together";
}

void BeamPickScene::update(App& app, const Input& in, float dt)
{
    const bool backTap = back_.update(in);
    const int picked = list_.update(in, dt);
    if (picked >= 0 && picked < (int)groups_.size()) {
        const Group& g = groups_[picked];
        if ((int)g.members.size() > beam::kMaxBundleItems) {
            sound::play(Sfx::Error);
            app.toast("Too many at once: try a smaller group");
            return;
        }
        beamui::sendSheet(app, groupItems(g), g.label);
        return;
    }
    if (picked >= 0 && picked - (int)groups_.size() < (int)rows_.size()) {
        beamui::sendSheet(app, itemAt(rows_[picked - groups_.size()]));
        return;
    }
    if (in.pressed(KEY_B) || backTap) {
        sound::play(Sfx::Close);
        app.pop();
    }
}

void BeamPickScene::drawTop(Gfx& g)
{
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 28, 372, 204);
    g.setDepth(depth::kContent);
    if (rows_.empty()) {
        drawEmptyState(g, 200, 120, "Nothing to send yet", "Add something in its app first.");
        return;
    }
    const int sel = list_.selected();
    if (sel >= 0 && sel < (int)groups_.size()) {
        const Group& grp = groups_[sel];
        g.textFit(grp.label.c_str(), 32, 40, 336, 0.7f, kInk);
        g.textFit(groupLine(grp).c_str(), 32, 66, 336, 0.45f, (int)grp.members.size() > beam::kMaxBundleItems ? kDanger : kInkSoft);
        // The first few, in two columns.
        const int shown = std::min<int>((int)grp.members.size(), 10);
        for (int k = 0; k < shown; k++) {
            const float x = 32 + (k / 5) * 170, y = 90 + (k % 5) * 17;
            g.textFit(("· " + beam::title(itemAt(grp.members[k]))).c_str(), x, y, 162, 0.42f, kInk);
        }
        if ((int)grp.members.size() > shown)
            g.text(("and " + std::to_string(grp.members.size() - shown) + " more").c_str(), 202, 90 + 4 * 17 + 17, 0.42f, kInkSoft);
        g.textWrapped("Press \uE000 to beam them together: the other 3DS sees them all and accepts or declines them at once. "
                      "A Palm gets them in one beam, like its Beam Category.", 32, 182, 0.42f, kInkSoft, 336);
        return;
    }
    const beam::Item it = itemAt(rows_[std::max(0, sel - (int)groups_.size())]);
    g.textFit(beam::title(it).c_str(), 32, 40, 336, 0.7f, kInk);
    g.text(beam::summary(it).c_str(), 32, 66, 0.45f, kInkSoft);
    g.textWrapped("Press \uE000 (or tap it twice) to beam it.", 32, 200, 0.45f, kInkSoft, 336);
}

void BeamPickScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    const char* heads[] = {"", "Send notes", "Send contacts", "Send events", "Send to-dos", "Send lists"};
    g.text(heads[(int)kind_], 160, 10, 0.55f, kInk, Align::Center);
    if (rows_.empty()) {
        drawEmptyState(g, 160, 120, "None here", "");
    } else {
        list_.draw(g, [&](Gfx& g, int i, float x, float y, float w, float h, bool sel) {
            if (i < (int)groups_.size()) {   // a group: tinted, with a stack of cards
                const Group& grp = groups_[i];
                g.roundRect(x + 4, y + 2, w - 14, h - 4, 10, sel ? ui(hex(0xFFFFFF)) : ui(hex(0xFFFFFF, 0x90)));
                g.roundRect(x + 4, y + 2, w - 14, h - 4, 10, fade(accent(), sel ? 0.16f : 0.10f));
                if (sel) g.roundRect(x + 4, y + 2, 4, h - 4, 2, accent());
                for (int k = 2; k >= 0; k--)   // the stack
                    g.roundRect(x + 16 + k * 3, y + 9 + (2 - k) * 3, 16, 20, 3, k ? fade(accent(), 0.35f + 0.2f * (2 - k)) : accent());
                g.textFit(grp.label.c_str(), x + 46, y + 4, w - 66, 0.5f, kInk);
                g.textFit(groupLine(grp).c_str(), x + 46, y + 21, w - 66, 0.4f,
                          (int)grp.members.size() > beam::kMaxBundleItems ? kDanger : kInkSoft);
                return;
            }
            const beam::Item it = itemAt(rows_[i - groups_.size()]);
            g.roundRect(x + 4, y + 2, w - 14, h - 4, 10, sel ? ui(hex(0xFFFFFF)) : ui(hex(0xFFFFFF, 0x90)));
            if (sel) g.roundRect(x + 4, y + 2, 4, h - 4, 2, accent());
            g.textFit(beam::title(it).c_str(), x + 14, y + 4, w - 34, 0.5f, kInk);
            g.textFit(beam::summary(it).c_str(), x + 14, y + 21, w - 34, 0.4f, kInkSoft);
        });
    }
    drawHints(g, "\uE000 Beam   \uE001 Back");
}

// ============================================================== a session
namespace {
constexpr float kKeyW = 88, kKeyH = 38, kKeyGap = 8, kKeysX = 20, kKeysY = 44;
constexpr float kActX = 60, kActY = 168, kActW = 200, kActH = 40;   // Cancel / Done
constexpr float kYesX = 24, kNoX = 168, kAnsY = 128, kAnsW = 128, kAnsH = 52;

int keyAt(const Input& in)
{
    for (int k = 0; k < 12; k++) {
        const float x = kKeysX + (k % 3) * (kKeyW + kKeyGap), y = kKeysY + (k / 3) * (kKeyH + kKeyGap);
        if (in.tappedIn(x, y, kKeyW, kKeyH)) return k;
    }
    return -1;
}
} // namespace

BeamSessionScene::BeamSessionScene(bool sending, Transport t, std::vector<beam::Item> items, Demo demo, std::string what,
                                   std::string note)
    : sending_(sending), transport_(t), items_(std::move(items)), what_(std::move(what)), note_(std::move(note)), demo_(demo)
{
    if (demo_ != Demo::None) {
        code_ = sending_ ? "482913" : demo_ == Demo::Code ? "48" : "";
        typing_ = demo_ == Demo::Code;
        if (demo_ == Demo::Accept) {
            pending_.items = items_;
            pending_.from = "Ada";
            hasPending_ = true;
        }
        started_ = true;
        return;
    }
    if (transport_ == Transport::Wireless && !sending_) {
        typing_ = true;   // first, the code from the sender's screen
        return;
    }
    if (transport_ == Transport::Wireless) code_ = beam::Session::newCode();
    begin();
}

BeamSessionScene::~BeamSessionScene() { session_.stop(); }

void BeamSessionScene::begin()
{
    started_ = true;
    awayStop_ = false;
    const int offset = settings().homeZoneSet ? settings().homeUtcOffset + (settings().homeDst ? 60 : 0) : 0;
    if (sending_) session_.startSend(transport_, items_, code_, what_);
    else session_.startReceive(transport_, code_, offset);
}

std::string BeamSessionScene::what() const
{
    if (items_.size() == 1) return quoted(beam::title(items_[0]));
    const std::string n = beam::describe(items_);
    return what_.empty() ? n : n + " · " + what_;
}

// A send that didn't get through (failed, or stopped by HOME or sleep): offer Retry.
bool BeamSessionScene::sendFailed() const
{
    return awayStop_ || session_.status().phase == beam::Session::Phase::Failed;
}

bool BeamSessionScene::running() const
{
    if (demo_ != Demo::None) return true;
    const auto p = session_.status().phase;
    return session_.running() && p != beam::Session::Phase::Done && p != beam::Session::Phase::Failed &&
           p != beam::Session::Phase::Cancelled;
}

void BeamSessionScene::decide(App& app, bool accept)
{
    if (accept) {
        const char* where = "";
        int stored = 0;
        for (const beam::Item& it : pending_.items)
            if (const char* w = beamui::store(it)) { where = w; stored++; }
        added_ += stored;
        char msg[96];
        if (stored < (int)pending_.items.size()) snprintf(msg, sizeof msg, "Couldn't save %d of them", (int)pending_.items.size() - stored);
        else if (stored == 1) snprintf(msg, sizeof msg, "Added to %s", where);
        else snprintf(msg, sizeof msg, "Added %s", beam::describe(pending_.items).c_str());
        sound::play(stored == (int)pending_.items.size() ? Sfx::Success : Sfx::Error);
        app.toast(msg);
    } else {
        sound::play(Sfx::Close);
    }
    if (!pending_.fromPalm && demo_ == Demo::None) session_.decide(accept);
    hasPending_ = false;
    pending_ = beam::Incoming();
}

void BeamSessionScene::update(App& app, const Input& in, float dt)
{
    time_ += dt;
    if (session_.takeStoppedByApt()) awayStop_ = true;
    const bool backTap = back_.update(in);

    if (typing_) {   // the receiver types the sender's code
        const int key = keyAt(in);
        held_ = -1;
        for (int k = 0; k < 12; k++) {
            const float x = kKeysX + (k % 3) * (kKeyW + kKeyGap), y = kKeysY + (k / 3) * (kKeyH + kKeyGap);
            if (in.holdingIn(x, y, kKeyW, kKeyH)) held_ = k;
        }
        int digit = -1;
        if (key >= 0 && key < 9) digit = key + 1;
        else if (key == 10) digit = 0;
        if (digit >= 0 && code_.size() < 6) { code_ += (char)('0' + digit); sound::play(Sfx::Tap); }
        if ((key == 9 || (in.pressed(KEY_B) && !code_.empty()))) {
            if (!code_.empty()) code_.pop_back();
            sound::play(Sfx::Tap);
        } else if (in.pressed(KEY_B) || backTap) {
            sound::play(Sfx::Close);
            app.pop();
            return;
        }
        if ((key == 11 || in.pressed(KEY_A)) && beam::isBeamCode(code_)) {
            typing_ = false;
            sound::play(Sfx::Open);
            if (demo_ == Demo::None) begin();
        }
        return;
    }

    if (!hasPending_ && demo_ == Demo::None && session_.takeIncoming(pending_)) {
        hasPending_ = true;
        sound::play(Sfx::Open);
    }
    if (hasPending_) {
        held_ = in.holdingIn(kYesX, kAnsY, kAnsW, kAnsH) ? 0 : in.holdingIn(kNoX, kAnsY, kAnsW, kAnsH) ? 1 : -1;
        if (in.pressed(KEY_A) || in.tappedIn(kYesX, kAnsY, kAnsW, kAnsH)) decide(app, true);
        else if (in.pressed(KEY_B) || in.tappedIn(kNoX, kAnsY, kAnsW, kAnsH)) decide(app, false);
        return;
    }

    held_ = in.holdingIn(kActX, kActY, kActW, kActH) ? 0 : -1;
    const bool act = in.pressed(KEY_A) || in.tappedIn(kActX, kActY, kActW, kActH);
    if (act) {
        if (running()) {   // Cancel
            session_.stop();
            sound::play(Sfx::Close);
            if (sending_ || demo_ != Demo::None) { app.pop(); return; }
        } else if (sending_ && !sendFailed()) {
            sound::play(Sfx::Close);
            app.pop();
            return;
        } else {   // receive again (or send again after HOME/sleep)
            sound::play(Sfx::Open);
            if (transport_ == Transport::Wireless && !sending_) { code_.clear(); typing_ = true; }
            else begin();
        }
    } else if (in.pressed(KEY_B) || backTap) {
        sound::play(Sfx::Close);
        app.pop();   // the destructor stops the session
    }
}

std::string BeamSessionScene::statusLine(const beam::Session::Status& s) const
{
    using P = beam::Session::Phase;
    const std::string peer = s.peer.empty() ? (transport_ == Transport::Palm ? "the Palm" : "the other 3DS") : s.peer;
    auto pct = [&]() { return s.total ? std::to_string((int)(100.0 * s.done / s.total)) + "%" : std::string(); };
    if (awayStop_) return "Stopped by the HOME Menu or sleep";
    switch (s.phase) {
    case P::Looking:
        if (sending_) return transport_ == Transport::Wireless ? "Waiting for the other 3DS…"
                           : transport_ == Transport::Palm ? "Looking for a Palm…" : "Looking for the other 3DS…";
        if (transport_ == Transport::Wireless)
            return s.wrongCode ? "Found a Folio, but not with this code" : "Looking for the 3DS showing this code…";
        return transport_ == Transport::Palm ? "Waiting for the Palm to beam…" : "Waiting for the other 3DS…";
    case P::Linked: return "Connected to " + peer;
    case P::Transferring: return (sending_ ? "Sending… " : "Receiving… ") + pct();
    case P::Waiting: return peer + " is deciding…";
    case P::Done:
        if (!sending_) return added_ ? "Done" : "Finished";
        if (transport_ == Transport::Palm) return "Sent to " + peer;
        if (s.accepted) return peer + (items_.size() > 1 ? " accepted them" : " accepted it");
        if (s.declined) return peer + (items_.size() > 1 ? " declined them" : " declined it");
        return s.error.empty() ? "Not sent" : "Not sent: " + s.error;
    case P::Failed: return s.error.empty() ? "Something went wrong" : s.error;
    case P::Cancelled: return "Cancelled";
    default: return "";
    }
}

void BeamSessionScene::drawCode(Gfx& g, const std::string& digits, float y, bool typing)
{
    SegmentStyle seg;
    seg.digitW = 26; seg.digitH = 44; seg.thickness = 6; seg.spacing = 8;
    seg.on = kInk; seg.off = kInkGhost;
    std::string shown = digits;
    if (typing) while (shown.size() < 6) shown += '8';   // unlit placeholders
    const std::string a = shown.substr(0, 3), b = shown.substr(3, 3);
    const float gw = segmentWidth(a.c_str(), seg), gap = 24;
    g.setDepth(depth::kHero);
    if (typing) {   // typed digits lit, the rest unlit
        SegmentStyle off = seg;
        off.on = kInkGhost;
        for (int i = 0; i < 6; i++) {
            const char d[2] = {shown[i], 0};
            const float x = (i < 3 ? 200 - gw - gap * 0.5f : 200 + gap * 0.5f) + (i % 3) * (seg.digitW + seg.spacing);
            segmentDraw(g, d, x, y, i < (int)digits.size() ? seg : off);
        }
    } else {
        segmentDraw(g, a.c_str(), 200 - gw - gap * 0.5f, y, seg);
        segmentDraw(g, b.c_str(), 200 + gap * 0.5f, y, seg);
    }
    g.setDepth(depth::kContent);
}

// The two devices and the beam between them.
void BeamSessionScene::drawHow(Gfx& g, float y)
{
    const u32 body = ui(hex(0xE4EAF0)), edge = inkA(0x40), beamC = accent();
    const u32 port = g_dark ? hex(0x8A5A66) : hex(0x3A2028);   // the IR windows
    const float pulse = 0.5f + 0.5f * std::sin(time_ * 4);
    if (transport_ == Transport::Palm) {
        // A Palm (its IR window at the top end) pointing at the back of a 3DS.
        g.roundRect(96, y + 8, 46, 62, 7, edge);
        g.roundRect(97, y + 9, 44, 60, 6, body);
        g.rect(103, y + 18, 32, 28, ui(hex(0x9FB39A)));
        g.roundRect(108, y + 2, 22, 8, 3, port);   // IR window
        for (int i = 0; i < 3; i++) g.circle(108 + i * 11, y + 56, 3, edge);
    } else {
        // Another 3DS, seen from above, its back edge toward ours.
        g.roundRect(70, y + 18, 84, 50, 8, edge);
        g.roundRect(71, y + 19, 82, 48, 7, body);
        g.roundRect(150, y + 36, 6, 14, 2, port);
        g.text("3DS", 112, y + 34, 0.45f, kInkSoft, Align::Center);
    }
    g.roundRect(246, y + 18, 84, 50, 8, edge);
    g.roundRect(247, y + 19, 82, 48, 7, body);
    g.roundRect(240, y + 36, 6, 14, 2, port);
    g.text("This 3DS", 288, y + 34, 0.45f, kInkSoft, Align::Center);
    const float cx = transport_ == Transport::Palm ? 160 : 166;
    for (int i = 0; i < 3; i++) {
        const float a = fmodf(time_ * 0.8f + i / 3.0f, 1.0f);
        g.circle(cx + a * 66, y + 43, 3.5f, fade(beamC, (1 - a) * (0.4f + 0.6f * pulse)));
    }
}

void BeamSessionScene::drawPreview(Gfx& g)
{
    const std::vector<beam::Item>& items = pending_.items;
    if (items.empty()) return;
    const beam::Item& it = items[0];
    const std::string from = pending_.from.empty() ? "someone" : pending_.from;
    g.text(("From " + from).c_str(), 32, 36, 0.45f, accent());
    float y = 54;
    if (items.size() > 1) {   // several: what they are, then their names in two columns
        g.text(beam::describe(items).c_str(), 32, y, 0.7f, kInk);
        y += 28;
        if (pending_.unreadable) {
            g.text((std::to_string(pending_.unreadable) + " more couldn't be read and are left out").c_str(), 32, y, 0.42f, kDanger);
            y += 18;
        }
        g.rect(32, y, 336, 1, inkA(0x20));
        y += 6;
        const int rows = (int)((214 - y) / 17), cap = rows * 2;
        const int shown = (int)items.size() > cap ? cap - 1 : (int)items.size();
        for (int i = 0; i < shown; i++) {
            const float x = 32 + (i / rows) * 172, yy = y + (i % rows) * 17;
            g.textFit(("· " + beam::title(items[i])).c_str(), x, yy, 164, 0.45f, kInk);
        }
        if (shown < (int)items.size())
            g.text(("and " + std::to_string(items.size() - shown) + " more").c_str(), 32 + 172, y + (rows - 1) * 17, 0.45f, kInkSoft);
        return;
    }
    g.textFit(beam::title(it).c_str(), 32, y, 336, 0.7f, kInk);
    g.text(beam::summary(it).c_str(), 32, y + 26, 0.45f, kInkSoft);
    y += 50;
    g.rect(32, y - 4, 336, 1, inkA(0x20));
    std::vector<std::string> lines;
    switch (it.kind) {
    case Kind::List:
        for (const listmath::Item& x : it.list.items) lines.push_back(std::string(x.done ? "✓ " : "□ ") + listmath::withQty(x.text, x.qty));
        break;
    case Kind::Note: {
        const std::string& b = it.note.body;
        size_t at = b.find('\n');
        while (at != std::string::npos && lines.size() < 8) {
            const size_t e = b.find('\n', at + 1);
            lines.push_back(b.substr(at + 1, e == std::string::npos ? std::string::npos : e - at - 1));
            at = e;
        }
        break;
    }
    case Kind::Contact: {
        const Contact& c = it.contact;
        if (!c.mobile.empty()) lines.push_back("Mobile  " + c.mobile);
        if (!c.home.empty()) lines.push_back("Home  " + c.home);
        if (!c.work.empty()) lines.push_back("Work  " + c.work);
        if (!c.email.empty()) lines.push_back(c.email);
        if (!c.address.empty()) lines.push_back(c.address.substr(0, c.address.find('\n')));
        if (!c.notes.empty()) lines.push_back(c.notes.substr(0, c.notes.find('\n')));
        break;
    }
    case Kind::Event: {
        const Event& e = it.event;
        lines.push_back(date::formatLong(e.date) + (e.allDay ? ", all day" : ", " + hm(e.start) + " – " + hm(e.end)));
        if (e.repeat) lines.push_back(std::string("Repeats ") + events::repeatName(e.repeat));
        if (!e.notes.empty()) lines.push_back(e.notes.substr(0, e.notes.find('\n')));
        break;
    }
    case Kind::Task: {
        const Task& t = it.task;
        lines.push_back("Priority " + std::to_string(t.priority) + (t.due ? ", due " + date::formatLong(t.due) : ""));
        if (!t.notes.empty()) lines.push_back(t.notes.substr(0, t.notes.find('\n')));
        break;
    }
    default: break;
    }
    // Two columns for long lists.
    const bool cols = lines.size() > 6;
    for (size_t i = 0; i < lines.size() && i < (cols ? 12u : 6u); i++) {
        const float x = cols ? 32 + (i / 6) * 170 : 32, yy = y + (i % 6) * 18;
        g.textFit(lines[i].c_str(), x, yy, cols ? 160 : 336, 0.45f, kInk);
    }
}

void BeamSessionScene::drawTop(Gfx& g)
{
    g.setDepth(depth::kPanel);
    drawPanel(g, 14, 28, 372, 204);
    g.setDepth(depth::kContent);

    if (hasPending_) { drawPreview(g); return; }

    beam::Session::Status s = session_.status();
    if (demo_ != Demo::None) {
        s = beam::Session::Status();
        s.phase = beam::Session::Phase::Looking;
    }
    const bool palm = transport_ == Transport::Palm;
    float y = 36;
    if (palm) {   // the experimental banner
        g.roundRect(32, y, 336, 22, 6, fade(hex(0xF0A020), 0.25f));
        g.text("Experimental: needs a real Palm to test", 200, y + 3, 0.45f, g_dark ? hex(0xF5C060) : hex(0x8A5A00), Align::Center);
        y += 28;
    }
    if (sending_) {
        g.textFit(("Beam " + what()).c_str(), 200, y, 336, 0.55f, kInk, Align::Center);
        y += 22;
    }
    if (transport_ == Transport::Wireless) {
        if (typing_) {
            g.textWrapped("Type the code shown on the sender's 3DS.", 40, y + 4, 0.45f, kInkSoft, 320);
            drawCode(g, code_, 96, true);
        } else if (sending_) {
            g.textWrapped("On the other 3DS, open Beam > Receive > Nearby 3DS and type:", 40, y, 0.45f, kInkSoft, 320);
            drawCode(g, code_, y + 34, false);
        } else {
            g.text("Code", 200, y, 0.45f, kInkSoft, Align::Center);
            drawCode(g, code_, y + 20, false);
        }
    } else {
        const char* how = palm ? (sending_ ? "On the Palm, set Prefs > General > Beam Receive to On. Point its top at the back of this 3DS, about 10 cm (4 in) away."
                                           : "On the Palm, pick an item and choose its Beam command. Point its top at the back of this 3DS, about 10 cm (4 in) away.")
                               : (sending_ ? "On the other 3DS, open Beam > Receive > Infrared (3DS). Point the backs of the consoles at each other, about 10 cm (4 in) apart."
                                           : "On the other 3DS, choose Share… > Infrared (3DS). Point the backs of the consoles at each other, about 10 cm (4 in) apart.");
        g.textWrapped(how, 32, y, 0.45f, kInkSoft, 336);
        drawHow(g, palm ? 124 : (sending_ ? 104 : 84));
    }
    if (typing_) return;

    // The status line, and progress.
    const std::string line = statusLine(s);
    const bool bad = s.phase == beam::Session::Phase::Failed || awayStop_;
    const bool good = s.phase == beam::Session::Phase::Done && (!sending_ || s.accepted);
    const u32 dot = bad ? kDanger : good ? kGood : fade(accent(), 0.5f + 0.5f * std::sin(time_ * 3));
    g.circle(36, 213, 4, dot);
    g.textFit(line.c_str(), 46, 204, 320, 0.48f, bad ? kDanger : kInk);
    if (s.phase == beam::Session::Phase::Transferring && s.total) {
        g.roundRect(46, 224, 300, 4, 2, inkA(0x20));
        g.roundRect(46, 224, 300.0f * s.done / s.total, 4, 2, accent());
    }
}

void BeamSessionScene::drawBottom(Gfx& g)
{
    back_.draw(g);
    const std::string head = (sending_ ? "Send · " : "Receive · ") + transportName(transport_);
    g.text(head.c_str(), 160, 10, 0.55f, kInk, Align::Center);

    if (typing_) {
        const char* const keys[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "Del", "0", "OK"};
        for (int k = 0; k < 12; k++) {
            const float x = kKeysX + (k % 3) * (kKeyW + kKeyGap), y = kKeysY + (k / 3) * (kKeyH + kKeyGap);
            const bool ok = k == 11, enabled = !ok || code_.size() == 6;
            if (ok) {
                drawButton(g, x, y, kKeyW, kKeyH, keys[k], held_ == k, enabled ? kBeamBottom : inkA(0x30));
                continue;
            }
            // Digit keys: light faces with ink labels (drawButton's labels are white).
            focus::add(x, y, kKeyW, kKeyH);
            const bool down = held_ == k;
            const float lift = down ? 0.0f : 2.0f;
            g.roundRect(x, y + 2, kKeyW, kKeyH, 10, kShadow);
            g.roundRect(x, y + 2 - lift, kKeyW, kKeyH, 10, down ? ui(hex(0xDDE7F0)) : ui(hex(0xFFFFFF, 0xF0)));
            const float sc = k == 9 ? 0.5f : 0.62f;
            g.text(keys[k], x + kKeyW / 2, y + 2 - lift + (kKeyH - g.lineHeight(sc)) / 2, sc, k == 9 ? kInkSoft : kInk,
                   Align::Center);
        }
        drawHints(g, " OK    Delete");
        return;
    }

    if (hasPending_) {
        const beam::Item& it = pending_.items[0];
        std::string q = pending_.items.size() == 1
            ? "Accept " + quoted(beam::title(it)) + " (" + beam::summary(it) + ") from " + (pending_.from.empty() ? "someone" : pending_.from) + "?"
            : "Accept all " + beam::describe(pending_.items) + " from " + (pending_.from.empty() ? "someone" : pending_.from) + "?";
        g.textWrapped(q.c_str(), 24, 44, 0.5f, kInk, 272);
        g.textWrapped("They're added as new items; nothing you have is changed.", 24, 100, 0.4f, kInkSoft, 272);
        drawButton(g, kYesX, kAnsY, kAnsW, kAnsH, "Accept", held_ == 0, kGood);
        drawButton(g, kNoX, kAnsY, kAnsW, kAnsH, "Decline", held_ == 1, kDanger);
        drawHints(g, " Accept    Decline");
        return;
    }

    const bool on = running();
    std::string info;
    if (sending_) info = on ? "Keep this screen open until it's done." : "";
    else info = on ? "Listening until you leave this screen. You'll see each item before it's added."
                   : (added_ ? std::to_string(added_) + (added_ == 1 ? " item added." : " items added.") : "Nothing was added.");
    if (sending_ && !note_.empty()) info += (info.empty() ? "" : " ") + note_;
    if (transport_ == Transport::Palm && on && !sending_)
        info += " A Palm doesn't wait: it hears \"received\" as soon as the item arrives here.";
    g.textWrapped(info.c_str(), 24, 50, 0.45f, kInkSoft, 272);
    const char* label = on ? "Cancel" : sending_ && !sendFailed() ? "Done" : sending_ ? "Retry" : "Receive again";
    drawButton(g, kActX, kActY, kActW, kActH, label, held_ == 0, on ? kDanger : kBeamBottom);
    drawHints(g, on ? " Cancel    Back" : sending_ && !sendFailed() ? " Done    Back" : sending_ ? " Retry    Back" : " Again    Back");
}
