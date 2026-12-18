// Host-side unit tests for Beam's Folio-to-Folio layer: checksums, SHA-256,
// framing, the pairing-code handshake, chunking and retransmission over a
// lossy loopback, the item JSON and sanitizing. Run: tools/test.sh
#include "beam/Crc.hpp"
#include "beam/Frame.hpp"
#include "beam/FolioLink.hpp"
#include "beam/Item.hpp"
#include "beam/MiniJson.hpp"
#include "beam/Sha256.hpp"

#include <cstdio>
#include <cstring>
#include <functional>
#include <random>

using namespace beam;
static int fails = 0;

static void expect(const char* what, const std::string& got, const std::string& want)
{
    if (got == want) return;
    fails++;
    printf("FAIL %s:\n  got  \"%s\"\n  want \"%s\"\n", what, got.c_str(), want.c_str());
}

static void expectTrue(const char* what, bool ok)
{
    if (ok) return;
    fails++;
    printf("FAIL %s\n", what);
}

static void expectInt(const char* what, long long got, long long want)
{
    if (got == want) return;
    fails++;
    printf("FAIL %s: got %lld, want %lld\n", what, got, want);
}

static Bytes bytesOf(const char* s) { return Bytes(s, s + strlen(s)); }

// ----------------------------------------------------------------- checksums
static void testChecksums()
{
    const Bytes check = bytesOf("123456789");
    expectInt("crc32 check value", crc32(check.data(), check.size()), 0xCBF43926);
    // CRC-16/X-25 (the IrDA FCS) check value.
    expectInt("fcs16 check value", fcs16(check.data(), check.size()), 0x906E);
    Bytes withFcs = check;
    const uint16_t f = fcs16(check.data(), check.size());
    withFcs.push_back((uint8_t)f);
    withFcs.push_back((uint8_t)(f >> 8));
    expectTrue("fcs residue", fcsOk(withFcs.data(), withFcs.size()));
    withFcs[3] ^= 1;
    expectTrue("fcs catches a flip", !fcsOk(withFcs.data(), withFcs.size()));

    const Digest abc = sha256("abc", 3);
    expect("sha256 abc", toHex(abc.data(), 32), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    const std::string longMsg = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    const Digest d2 = sha256(longMsg.data(), longMsg.size());
    expect("sha256 two blocks", toHex(d2.data(), 32), "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    // RFC 4231 test case 2.
    const std::string key = "Jefe", msg = "what do ya want for nothing?";
    const Digest h = hmacSha256((const uint8_t*)key.data(), key.size(), (const uint8_t*)msg.data(), msg.size());
    expect("hmac rfc4231 #2", toHex(h.data(), 32), "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");
    // RFC 7914: PBKDF2-HMAC-SHA256("passwd", "salt", 1, 64), first 16 bytes.
    const std::vector<uint8_t> dk = pbkdf2Sha256("passwd", "salt", 1, 64);
    expect("pbkdf2 rfc7914", toHex(dk.data(), 16), "55ac046e56e3089fec1691c22544b605");
    expectInt("pbkdf2 length", (long long)dk.size(), 64);
}

// ------------------------------------------------------------------ frames
static void testFrames()
{
    Frame f;
    f.type = FrameType::Data;
    f.flags = 1;
    f.session = 0xAB;
    f.seq = 0x1234;
    f.payload = bytesOf("hello");
    Bytes b = encodeFrame(f);
    expectInt("frame size", (long long)b.size(), 10 + 5 + 4);
    expectInt("frame magic", b[0] == 'F' && b[1] == 'B', 1);
    Frame g;
    expectTrue("frame decodes", decodeFrame(b.data(), b.size(), g) == Decode::Ok);
    expectTrue("frame fields", g.type == FrameType::Data && g.flags == 1 && g.session == 0xAB && g.seq == 0x1234 && g.payload == f.payload);
    Bytes bad = b;
    bad[12] ^= 0x40;
    expectTrue("frame crc", decodeFrame(bad.data(), bad.size(), g) == Decode::BadCrc);
    bad = b;
    bad[0] = 'X';
    expectTrue("frame magic check", decodeFrame(bad.data(), bad.size(), g) == Decode::BadMagic);
    expectTrue("frame short", decodeFrame(b.data(), 9, g) == Decode::TooShort);
    bad = b;
    bad.pop_back();
    expectTrue("frame truncated", decodeFrame(bad.data(), bad.size(), g) == Decode::BadLength);
    bad = b;
    bad[8] = 0xFF; bad[9] = 0xFF;   // claims 65535 bytes
    expectTrue("frame huge length", decodeFrame(bad.data(), bad.size(), g) == Decode::BadLength);
    // Random garbage never decodes as a frame, nor crashes.
    std::mt19937 rng(7);
    int decoded = 0;
    for (int i = 0; i < 20000; i++) {
        Bytes r(rng() % 64);
        for (auto& c : r) c = (uint8_t)rng();
        if (r.size() > 2) { r[0] = 'F'; r[1] = 'B'; }
        if (decodeFrame(r.data(), r.size(), g) == Decode::Ok) decoded++;
    }
    expectInt("garbage frames", decoded, 0);
}

// -------------------------------------------------------------------- SIR
static void testSir()
{
    // Escaping: C0 C1 7D inside are sent as 7D, x^20.
    const Bytes data{0x01, 0xC0, 0x7D, 0xC1, 0x02};
    const Bytes w = sirWrap(data, 2);
    expectInt("sir xbofs", w[0] == 0xFF && w[1] == 0xFF && w[2] == 0xC0, 1);
    expectInt("sir escapes", w[4] == 0x7D && w[5] == 0xE0 && w[6] == 0x7D && w[7] == 0x5D && w[8] == 0x7D && w[9] == 0xE1, 1);
    expectInt("sir eof", w.back(), 0xC1);
    SirDeframer d;
    d.feed(w.data(), w.size());
    Bytes out;
    expectTrue("sir round trip", d.take(out) && out == data);
    expectTrue("sir one frame", !d.take(out));

    // A known IrLAP frame: an XID command from the IrLAP spec's discovery,
    // A=FF C=3F, FI=01, saddr 0x12345678, daddr broadcast, 6 slots, slot 0, v0.
    const Bytes xid{0xFF, 0x3F, 0x01, 0x78, 0x56, 0x34, 0x12, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0x00, 0x00};
    Bytes air = sirWrap(xid, 0);
    // Split across reads with noise before it, and a frame with a bad FCS after.
    Bytes noise{0x00, 0x13, 0xC1, 0x55};
    d.feed(noise.data(), noise.size());
    d.feed(air.data(), 5);
    d.feed(air.data() + 5, air.size() - 5);
    Bytes corrupt = air;
    corrupt[4] ^= 0x08;
    d.feed(corrupt.data(), corrupt.size());
    expectTrue("sir split read", d.take(out) && out == xid);
    expectTrue("sir bad fcs dropped", !d.take(out));
    expectInt("sir bad fcs counted", d.badFcs(), 1);
    // Abort sequence: CE EOF.
    const Bytes aborted{0xC0, 0x01, 0x02, 0x7D, 0xC1};
    d.feed(aborted.data(), aborted.size());
    expectTrue("sir abort", !d.take(out));
    expectInt("sir abort counted", d.aborted(), 1);
    // A BOF inside a frame restarts it.
    Bytes restart{0xC0, 0x99, 0x98};
    restart.insert(restart.end(), air.begin(), air.end());
    d.feed(restart.data(), restart.size());
    expectTrue("sir restart", d.take(out) && out == xid);
    // Oversized frames are dropped.
    SirDeframer small(16);
    Bytes big(40, 0x11);
    Bytes bigAir = sirWrap(big);
    small.feed(bigAir.data(), bigAir.size());
    expectTrue("sir oversize", !small.take(out));
}

// ------------------------------------------------------------- the link
struct Wire {
    double loss = 0;
    std::mt19937 rng{1};
    int dropped = 0;
    bool lose() { if (loss <= 0) return false; bool l = std::uniform_real_distribution<double>(0, 1)(rng) < loss; dropped += l; return l; }
};

// Runs a sender and a receiver against each other; the receiver's user
// answers with `accept` after `thinkMs`. Returns the time taken.
static uint64_t run(FolioLink& s, FolioLink& r, Wire& wire, bool accept, uint64_t thinkMs,
                    std::vector<std::string>* got = nullptr, uint64_t limitMs = 600000, bool echo = false)
{
    uint64_t now = 1000;
    s.start(now);
    r.start(now);
    uint64_t itemAt = 0;
    bool pending = false;
    while (now < limitMs && !(s.finished() && r.finished())) {
        Bytes p;
        while (s.takePacket(p)) {
            if (echo) s.onPacket(p.data(), p.size(), now);   // infrared: we hear ourselves
            if (!wire.lose()) r.onPacket(p.data(), p.size(), now);
        }
        while (r.takePacket(p)) {
            if (echo) r.onPacket(p.data(), p.size(), now);
            if (!wire.lose()) s.onPacket(p.data(), p.size(), now);
        }
        uint8_t kind;
        std::string payload;
        if (r.takeItem(kind, payload)) {
            if (got) got->push_back(payload);
            itemAt = now;
            pending = true;
        }
        if (pending && now - itemAt >= thinkMs) {
            r.decide(accept);
            pending = false;
        }
        now += 10;
        s.tick(now);
        r.tick(now);
    }
    return now;
}

static FolioLink::Config cfg(FolioLink::Role role, uint8_t nonceSeed, bool code, const std::string& pin = "123456")
{
    FolioLink::Config c;
    c.role = role;
    c.nonce.resize(16);
    for (int i = 0; i < 16; i++) c.nonce[i] = (uint8_t)(nonceSeed * 31 + i * 7);
    c.name = role == FolioLink::Role::Sender ? "Ada" : "Grace";
    c.useCode = code;
    if (code) c.authKey = deriveCodeKeys(pin).authKey;
    return c;
}

static std::string bigPayload(size_t n)
{
    std::string s;
    for (size_t i = 0; i < n; i++) s += (char)('a' + (i * 7 + i / 13) % 26);
    return s;
}

static void testLink()
{
    // Keys: the same code gives the same keys; another gives others.
    const CodeKeys k1 = deriveCodeKeys("482913"), k2 = deriveCodeKeys("482913"), k3 = deriveCodeKeys("482914");
    expectTrue("code keys stable", k1.authKey == k2.authKey && k1.passphrase == k2.passphrase);
    expectTrue("code keys differ", k1.authKey != k3.authKey && k1.passphrase != k3.passphrase);
    expectInt("passphrase length", (long long)k1.passphrase.size(), 32);
    expectTrue("code format", isBeamCode("012345") && !isBeamCode("12345") && !isBeamCode("12a456"));

    {   // Clean wire, with the code, accepted.
        FolioLink s(cfg(FolioLink::Role::Sender, 1, true)), r(cfg(FolioLink::Role::Receiver, 2, true));
        const std::string payload = bigPayload(5000);
        s.queue(1, payload);
        s.finish();
        Wire w;
        std::vector<std::string> got;
        run(s, r, w, true, 500, &got);
        expectTrue("clean: sender done", s.phase() == FolioLink::Phase::Done);
        expectTrue("clean: receiver done", r.phase() == FolioLink::Phase::Done);
        expectTrue("clean: payload", got.size() == 1 && got[0] == payload);
        expectInt("clean: accepted", s.accepted(), 1);
        expect("clean: names", s.peerName() + "/" + r.peerName(), "Grace/Ada");
    }
    {   // Declined.
        FolioLink s(cfg(FolioLink::Role::Sender, 3, true)), r(cfg(FolioLink::Role::Receiver, 4, true));
        s.queue(1, "x");
        s.finish();
        Wire w;
        run(s, r, w, false, 3000);
        expectInt("declined", s.declined(), 1);
        expectTrue("declined: done", s.phase() == FolioLink::Phase::Done);
    }
    {   // Wrong code: the sender sees the receiver's tag fail and stops.
        FolioLink s(cfg(FolioLink::Role::Sender, 5, true, "111111")), r(cfg(FolioLink::Role::Receiver, 6, true, "222222"));
        s.queue(1, "secret");
        s.finish();
        Wire w;
        std::vector<std::string> got;
        run(s, r, w, true, 0, &got, 20000);
        expectTrue("wrong code: sender fails", s.phase() == FolioLink::Phase::Failed && s.error() == "The code didn't match");
        expectTrue("wrong code: nothing received", got.empty());
    }
    {   // A forged Auth (a sender that skips the check) is refused by the receiver.
        FolioLink::Config rc = cfg(FolioLink::Role::Receiver, 8, true, "222222");
        FolioLink r(rc);
        r.start(0);
        FolioLink::Config sc = cfg(FolioLink::Role::Sender, 7, true, "111111");
        Frame hello;
        hello.type = FrameType::Hello;
        hello.session = sc.nonce[0];
        hello.seq = 1;
        hello.payload = {1, 1, 1};
        hello.payload.insert(hello.payload.end(), sc.nonce.begin(), sc.nonce.end());
        hello.payload.push_back(0);
        Bytes b = encodeFrame(hello);
        r.onPacket(b.data(), b.size(), 10);
        Frame auth;
        auth.type = FrameType::Auth;
        auth.session = sc.nonce[0];
        auth.seq = 2;
        auth.payload.assign(32, 0x42);
        b = encodeFrame(auth);
        r.onPacket(b.data(), b.size(), 20);
        expectTrue("forged auth refused", r.phase() == FolioLink::Phase::Failed);
        uint8_t kind; std::string p;
        expectTrue("forged auth: no item", !r.takeItem(kind, p));
    }
    {   // Infrared style: no code, small chunks, 30% loss each way, and echoes.
        FolioLink::Config sc = cfg(FolioLink::Role::Sender, 9, false), rc = cfg(FolioLink::Role::Receiver, 10, false);
        sc.chunk = 200;
        sc.rtoMs = 400;
        FolioLink s(sc), r(rc);
        const std::string a = bigPayload(3000), b = bigPayload(777);
        s.queue(5, a);
        s.queue(1, b);
        s.finish();
        Wire w;
        w.loss = 0.3;
        std::vector<std::string> got;
        run(s, r, w, true, 200, &got, 900000, true);
        expectTrue("lossy: done", s.phase() == FolioLink::Phase::Done);
        expectTrue("lossy: both items intact", got.size() == 2 && got[0] == a && got[1] == b);
        expectInt("lossy: accepted", s.accepted(), 2);
        expectTrue("lossy: resent", s.resends() > 0 && w.dropped > 0);
    }
    {   // Mismatch: a coded sender and an infrared (no code) receiver.
        FolioLink s(cfg(FolioLink::Role::Sender, 11, true)), r(cfg(FolioLink::Role::Receiver, 12, false));
        s.queue(1, "x");
        s.finish();
        Wire w;
        run(s, r, w, true, 0, nullptr, 20000);
        expectTrue("mode mismatch fails", s.phase() == FolioLink::Phase::Failed);
    }
    {   // Total loss: the sender gives up (Hello waits forever, so link up first).
        FolioLink::Config sc = cfg(FolioLink::Role::Sender, 13, false);
        sc.maxRetries = 5;
        FolioLink s(sc), r(cfg(FolioLink::Role::Receiver, 14, false));
        s.queue(1, bigPayload(5000));
        s.finish();
        uint64_t now = 0;
        s.start(now);
        Bytes p;
        bool cut = false;
        for (int i = 0; i < 4000 && !s.finished(); i++) {
            while (s.takePacket(p)) if (!cut) r.onPacket(p.data(), p.size(), now);
            while (r.takePacket(p)) if (!cut) s.onPacket(p.data(), p.size(), now);
            if (s.phase() == FolioLink::Phase::Sending && s.bytesDone() > 0) cut = true;
            now += 10;
            s.tick(now);
            r.tick(now);
        }
        expectTrue("cut: sender fails", s.phase() == FolioLink::Phase::Failed && s.error() == "Lost the connection");
        for (int i = 0; i < 2000; i++) { now += 10; r.tick(now); }
        expectTrue("cut: receiver times out", r.phase() == FolioLink::Phase::Failed);
    }
    {   // Cancel from the receiver mid-transfer.
        FolioLink::Config sc = cfg(FolioLink::Role::Sender, 15, false);
        sc.chunk = 100;
        FolioLink s(sc), r(cfg(FolioLink::Role::Receiver, 16, false));
        s.queue(1, bigPayload(5000));
        s.finish();
        uint64_t now = 0;
        s.start(now);
        Bytes p;
        for (int i = 0; i < 4000 && !s.finished(); i++) {
            while (s.takePacket(p)) r.onPacket(p.data(), p.size(), now);
            while (r.takePacket(p)) s.onPacket(p.data(), p.size(), now);
            if (r.bytesDone() > 1000 && !r.finished()) r.cancel(now);
            now += 10;
            s.tick(now);
            r.tick(now);
        }
        expectTrue("cancel reaches sender", s.phase() == FolioLink::Phase::Cancelled);
    }
    {   // Limits: oversized offers and too many items are refused.
        FolioLink::Config rc = cfg(FolioLink::Role::Receiver, 18, false);
        rc.maxItemBytes = 1000;
        rc.maxItems = 1;
        FolioLink s(cfg(FolioLink::Role::Sender, 17, false)), r(rc);
        s.queue(1, bigPayload(2000));
        s.queue(1, "small");
        s.queue(1, "second small");
        s.finish();
        Wire w;
        std::vector<std::string> got;
        run(s, r, w, true, 10, &got);
        expectInt("limits: refused", s.refused(), 2);
        expectInt("limits: one taken", (long long)got.size(), 1);
        expectTrue("limits: done", s.phase() == FolioLink::Phase::Done);
    }
    {   // Frames from another session are ignored by a busy receiver.
        FolioLink s(cfg(FolioLink::Role::Sender, 19, false)), r(cfg(FolioLink::Role::Receiver, 20, false));
        FolioLink intruder(cfg(FolioLink::Role::Sender, 21, false));
        s.queue(1, "real");
        s.finish();
        intruder.queue(1, "fake");
        intruder.finish();
        uint64_t now = 0;
        s.start(now);
        intruder.start(now);
        std::vector<std::string> got;
        Bytes p;
        for (int i = 0; i < 3000 && !(s.finished() && r.finished()); i++) {
            while (s.takePacket(p)) r.onPacket(p.data(), p.size(), now);
            while (r.takePacket(p)) { s.onPacket(p.data(), p.size(), now); intruder.onPacket(p.data(), p.size(), now); }
            while (intruder.takePacket(p)) r.onPacket(p.data(), p.size(), now);
            uint8_t k; std::string pl;
            if (r.takeItem(k, pl)) { got.push_back(pl); r.decide(true); }
            now += 10;
            s.tick(now); r.tick(now); intruder.tick(now);
        }
        expectTrue("intruder ignored", got.size() == 1 && got[0] == "real");
    }
}

// ------------------------------------------------------------------- items
static void testItems()
{
    Item n;
    n.kind = Kind::Note;
    n.note.body = "Groceries\nEggs, \"oat\" milk\tand \xC3\xA9" "clairs \xF0\x9F\x8D\xB0";
    n.note.category = 2;
    Item back;
    expectTrue("note round trip", fromJson(toJson(n), back) && back.note.body == n.note.body && back.note.category == 2);
    expect("note title", title(back), "Groceries");
    expect("note summary", summary(back), "a note, 7 words");

    Item c;
    c.kind = Kind::Contact;
    c.contact.first = "Ada"; c.contact.last = "Lovelace"; c.contact.company = "Analytical Engines";
    c.contact.mobile = "555-0142"; c.contact.email = "ada@example.com";
    c.contact.address = "12 St James's Square\nLondon"; c.contact.birthday = 18151210; c.contact.notes = "First programmer.";
    expectTrue("contact round trip", fromJson(toJson(c), back) && back.contact.last == "Lovelace" &&
               back.contact.address == c.contact.address && back.contact.birthday == 18151210 && back.contact.email == c.contact.email);
    expect("contact summary", summary(back), "a contact at Analytical Engines");

    Item e;
    e.kind = Kind::Event;
    e.event.title = "Dentist"; e.event.date = 20261218; e.event.start = 9 * 60 + 30; e.event.end = 10 * 60;
    e.event.repeat = events::Weekly; e.event.color = 4; e.event.notes = "Bring forms";
    expectTrue("event round trip", fromJson(toJson(e), back) && back.event.title == "Dentist" && back.event.date == 20261218 &&
               back.event.start == 570 && back.event.end == 600 && back.event.repeat == events::Weekly && back.event.color == 4);
    expect("event summary", summary(back), "an event on Fri, Dec 18, 9:30, repeats weekly");

    Item t;
    t.kind = Kind::Task;
    t.task.title = "Call the dentist"; t.task.priority = 1; t.task.due = 20261218;
    expectTrue("task round trip", fromJson(toJson(t), back) && back.task.title == t.task.title && back.task.priority == 1 && back.task.due == 20261218);

    Item l;
    l.kind = Kind::List;
    l.list.name = "Groceries"; l.list.color = 3; l.list.icon = listmath::IconCart;
    for (int i = 0; i < 12; i++) {
        listmath::Item x;
        x.id = 100 + i; x.text = "Item " + std::to_string(i); x.qty = i % 3; x.done = i % 4 == 0;
        l.list.items.push_back(x);
    }
    expectTrue("list round trip", fromJson(toJson(l), back) && back.list.name == "Groceries" && back.list.items.size() == 12 &&
               back.list.items[2].qty == 2 && back.list.items[4].done && back.list.icon == listmath::IconCart);
    expect("list summary", summary(back), "a list, 12 items");
    expectInt("list ids renumbered", back.list.items[0].id, 1);
}

static void testHostile()
{
    Item out;
    std::string why;
    expectTrue("not json", !fromJson("{nope", out, &why));
    expectTrue("wrong envelope", !fromJson("{\"type\":\"note\",\"item\":{\"body\":\"x\"}}", out));
    expectTrue("unknown type", !fromJson("{\"folio\":\"beam\",\"v\":1,\"type\":\"journal\",\"item\":{\"text\":\"x\"}}", out));
    expectTrue("expenses refused", !fromJson("{\"folio\":\"beam\",\"v\":1,\"type\":\"expense\",\"item\":{}}", out));
    expectTrue("scribble refused", !fromJson("{\"folio\":\"beam\",\"v\":1,\"type\":\"note\",\"item\":{\"body\":\"x\",\"scribble\":true}}", out));
    expectTrue("empty note refused", !fromJson("{\"folio\":\"beam\",\"v\":1,\"type\":\"note\",\"item\":{\"body\":\"  \"}}", out));
    // Oversized.
    std::string huge = "{\"folio\":\"beam\",\"v\":1,\"type\":\"note\",\"item\":{\"body\":\"" + std::string(70000, 'a') + "\"}}";
    expectTrue("oversized refused", !fromJson(huge, out));
    // A note just under the item limit is cut to the note limit.
    std::string longNote = "{\"folio\":\"beam\",\"v\":1,\"type\":\"note\",\"item\":{\"body\":\"" + std::string(60000, 'b') + "\"}}";
    expectTrue("long note cut", fromJson(longNote, out) && out.note.body.size() == kMaxNoteBytes);
    // Invalid UTF-8 and control characters are dropped; escapes decoded.
    std::string bad = "{\"folio\":\"beam\",\"v\":1,\"type\":\"task\",\"item\":{\"title\":\"A\xFF\xC0" "B\\u0007C\\u00e9\\ud83d\\ude00\\n2\",\"priority\":99,\"due\":20261340}}";
    expectTrue("bad utf8 parsed", fromJson(bad, out));
    expect("bad utf8 cleaned", out.task.title, "ABC\xC3\xA9\xF0\x9F\x98\x80 2");
    expectInt("priority clamped", out.task.priority, 5);
    expectInt("bad date dropped", out.task.due, 0);
    expectTrue("lone surrogate refused", !fromJson("{\"folio\":\"beam\",\"v\":1,\"type\":\"task\",\"item\":{\"title\":\"\\udc00\"}}", out));
    // Deep nesting.
    std::string deep = "{\"folio\":\"beam\",\"v\":1,\"type\":\"note\",\"item\":{\"body\":\"x\",\"z\":" + std::string(50, '[') + std::string(50, ']') + "}}";
    expectTrue("deep nesting refused", !fromJson(deep, out));
    // Event with no valid date is refused; times clamped.
    expectTrue("event without date", !fromJson("{\"folio\":\"beam\",\"v\":1,\"type\":\"event\",\"item\":{\"title\":\"x\",\"date\":0}}", out));
    expectTrue("event clamps", fromJson("{\"folio\":\"beam\",\"v\":1,\"type\":\"event\",\"item\":{\"title\":\"x\",\"date\":20240229,\"start\":-5,\"end\":99999,\"repeat\":9,\"color\":-1}}", out) &&
               out.event.start == 0 && out.event.end == 1440 && out.event.repeat == 4 && out.event.color == 0);
    // A list with too many items is cut; empty texts dropped.
    std::string many = "{\"folio\":\"beam\",\"v\":1,\"type\":\"list\",\"item\":{\"name\":\"L\",\"items\":[";
    for (int i = 0; i < 700; i++) many += std::string(i ? "," : "") + "{\"text\":\"" + (i == 3 ? "" : "x") + "\",\"qty\":5000}";
    many += "]}}";
    expectTrue("big list parsed", fromJson(many, out));
    expectInt("big list cut", (long long)out.list.items.size(), kMaxListItems - 1);
    expectInt("qty clamped", out.list.items[0].qty, listmath::kMaxQty);
    // Trailing garbage, numbers with exponents.
    expectTrue("trailing garbage", !fromJson("{\"folio\":\"beam\",\"v\":1,\"type\":\"note\",\"item\":{\"body\":\"x\"}} x", out));
    expectTrue("exponent refused", !fromJson("{\"folio\":\"beam\",\"v\":1e3,\"type\":\"note\",\"item\":{\"body\":\"x\"}}", out));
    // Fuzz: random mutations of a valid item never crash and always sanitize.
    Item l;
    l.kind = Kind::List;
    l.list.name = "Groceries";
    for (int i = 0; i < 5; i++) { listmath::Item x; x.text = "thing"; l.list.items.push_back(x); }
    const std::string good = toJson(l);
    std::mt19937 rng(3);
    for (int i = 0; i < 5000; i++) {
        std::string m = good;
        for (int k = 0; k < 3; k++) m[rng() % m.size()] = (char)rng();
        if (fromJson(m, out)) expectTrue("fuzz sane", out.list.items.size() <= (size_t)kMaxListItems && out.list.name.size() <= 100);
    }
}

// ------------------------------------------------------------------ bundles
static void testBundles()
{
    std::vector<Item> v;
    for (int i = 0; i < 120; i++) {
        Item c;
        c.kind = Kind::Contact;
        c.contact.first = "Guest";
        c.contact.last = std::to_string(i);
        c.contact.mobile = "555-01" + std::to_string(i % 100);
        v.push_back(c);
    }
    expect("describe contacts", describe(v), "120 contacts");
    std::vector<Item> back;
    int bad = -1;
    std::string b = toBundle(v);
    expectTrue("bundle round trip", fromBundle(b, back, &bad) && back.size() == 120 && back[77].contact.last == "77" &&
               back[77].contact.mobile == "555-0177" && bad == 0);

    // Mixed kinds, and a scribble's ink goes along.
    std::vector<Item> mixed(3);
    mixed[0].kind = Kind::Note;
    mixed[0].note.body = "Groceries\nEggs";
    mixed[1].kind = Kind::Note;
    mixed[1].note.scribble = true;
    mixed[1].ink = std::string("SCB2") + std::string(200, '\x05');
    mixed[2].kind = Kind::List;
    mixed[2].list.name = "Packing";
    expect("describe mixed", describe(mixed), "3 items");
    expect("describe one", describe(std::vector<Item>{mixed[2]}), "Packing");
    expectTrue("mixed bundle", fromBundle(toBundle(mixed), back) && back.size() == 3 && back[1].note.scribble &&
               back[1].ink == mixed[1].ink && back[2].list.name == "Packing");

    // An unreadable item is left out and counted; the rest still arrive.
    std::string one = toJson(v[0]), two = "{\"folio\":\"beam\",\"v\":1,\"type\":\"journal\",\"item\":{}}";
    auto frame = [](const std::string& j) {
        std::string o;
        for (int sh = 24; sh >= 0; sh -= 8) o += (char)(j.size() >> sh & 0xFF);
        return o + j;
    };
    expectTrue("bundle skips unreadable", fromBundle("FBN1" + frame(one) + frame(two), back, &bad) && back.size() == 1 && bad == 1);
    expectTrue("bundle all unreadable", !fromBundle("FBN1" + frame(two), back, &bad) && back.empty());

    // Malformed bundles are refused whole.
    expectTrue("bundle magic", !fromBundle("FBN2" + frame(one), back));
    expectTrue("bundle empty", !fromBundle("FBN1", back));
    expectTrue("bundle short length", !fromBundle("FBN1" + frame(one) + std::string("\0\0", 2), back) && back.empty());
    std::string longer = "FBN1" + frame(one);
    longer[7] = (char)(longer[7] + 5);   // claims 5 bytes more than there are
    expectTrue("bundle overrun", !fromBundle(longer, back));
    expectTrue("bundle zero length", !fromBundle("FBN1" + std::string(4, '\0') + frame(one), back));
    std::vector<Item> lots(kMaxBundleItems + 1, v[0]);
    expectTrue("bundle too many", !fromBundle(toBundle(lots), back));
    lots.resize(kMaxBundleItems);
    expectTrue("bundle at the limit", fromBundle(toBundle(lots), back) && (int)back.size() == kMaxBundleItems);
    expectTrue("bundle too big", !fromBundle("FBN1" + std::string(kMaxBundleBytes, 'x'), back));

    // Fuzz: mutated bundles never crash, and what comes out is sane.
    std::mt19937 rng(11);
    const std::string good = toBundle(std::vector<Item>(v.begin(), v.begin() + 5));
    for (int i = 0; i < 3000; i++) {
        std::string m = good;
        for (int k = 0; k < 3; k++) m[rng() % m.size()] = (char)rng();
        if (fromBundle(m, back)) expectTrue("bundle fuzz sane", back.size() <= 5 && !back.empty());
    }

    // Over the link: one offer of kind 6, 30% loss, small chunks, one Accept.
    {
        FolioLink::Config sc = cfg(FolioLink::Role::Sender, 21, false), rc = cfg(FolioLink::Role::Receiver, 22, false);
        sc.chunk = 480;
        sc.rtoMs = 400;
        FolioLink s(sc), r(rc);
        s.queue(kBundleKind, b);
        s.finish();
        Wire w;
        w.loss = 0.3;
        std::vector<std::string> got;
        run(s, r, w, true, 800, &got, 2000000, true);
        expectTrue("bundle link: done", s.phase() == FolioLink::Phase::Done);
        expectInt("bundle link: one answer", s.accepted(), 1);
        expectTrue("bundle link: arrived", got.size() == 1 && fromBundle(got[0], back) && back.size() == 120);
    }
    {   // A single item may not be bundle-sized; a bundle may not be bigger than its limit.
        FolioLink s(cfg(FolioLink::Role::Sender, 23, false)), r(cfg(FolioLink::Role::Receiver, 24, false));
        s.queue(1, bigPayload(100 * 1024));
        s.queue(kBundleKind, "FBN1" + bigPayload(kMaxBundleBytes));
        s.queue(7, "x");
        s.finish();
        Wire w;
        std::vector<std::string> got;
        run(s, r, w, true, 0, &got, 60000);
        expectInt("oversize: refused", s.refused(), 3);
        expect("unknown kind: message", s.error(), "The other Folio can't take this kind of item");
        expectTrue("oversize: nothing arrived", got.empty());
    }
}

int main()
{
    testChecksums();
    testFrames();
    testSir();
    testLink();
    testItems();
    testHostile();
    testBundles();
    if (fails) {
        printf("beam: %d failure(s)\n", fails);
        return 1;
    }
    printf("beam: all tests passed\n");
    return 0;
}
