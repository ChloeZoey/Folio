// Host-side unit tests for Beam's experimental Palm (IrDA/IrOBEX) stack:
// IrLAP frames and negotiation, IrLMP, IAS, TinyTP, OBEX, a full loopback of
// our sender against our own Palm-like receiver over a lossy SIR wire, and
// the vCard / vCalendar / memo formats with samples in the form Palm OS's
// built-in apps write them. Run: tools/test.sh
#include "beam/Crc.hpp"
#include "beam/Frame.hpp"
#include "beam/Ias.hpp"
#include "beam/Irlap.hpp"
#include "beam/Irlmp.hpp"
#include "beam/NotePad.hpp"
#include "beam/Obex.hpp"
#include "beam/PalmBeam.hpp"
#include "beam/PalmFormats.hpp"
#include "beam/Tinytp.hpp"

#include <cstdio>
#include <cstring>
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
static std::string hex(const Bytes& b)
{
    std::string s;
    char t[4];
    for (uint8_t c : b) { snprintf(t, sizeof t, "%02X", c); s += t; }
    return s;
}
static Bytes str(const char* s) { return Bytes(s, s + strlen(s)); }

// ------------------------------------------------------------------- IrLAP
static void testIrlapFrames()
{
    using namespace irlap;
    // Our parameters: baud 9600 only, 500 ms, data 64..2048, window 1,
    // no extra BOFs, 10 ms min turnaround, 3/8/12 s disconnect.
    expect("params bytes", hex(encodeParams(Params())), "01010282010183013F840101850180860101080107");
    Params p;
    const Bytes linuxStyle{0x01, 0x02, 0x3E, 0x00, 0x82, 0x01, 0x01, 0x83, 0x01, 0x3F, 0x84, 0x01, 0x7F, 0x85, 0x01, 0x80,
                           0x86, 0x01, 0x07, 0x08, 0x01, 0x07, 0x77, 0x01, 0x00};   // 2-byte baud, an unknown PI at the end
    expectTrue("params parse", parseParams(linuxStyle.data(), linuxStyle.size(), p));
    expectInt("baud mask", p.baud, 0x3E);
    expectInt("highest baud", baudOf(p.baud), 115200);
    expectInt("common baud", baudOf((uint16_t)(p.baud & Params().baud)), 9600);
    expectInt("data size", dataSizeBytes(p.dataSize), 2048);
    expectInt("min turnaround", minTurnaroundUs(p.minTurn), 10000);
    expectInt("extra bofs at 9600", extraBofs(0x01), 4);
    expectInt("no extra bofs", extraBofs(0x80), 0);
    const Bytes truncated{0x01, 0x05, 0x02};
    expectTrue("params truncated", !parseParams(truncated.data(), truncated.size(), p));

    // XID command (IrLAP 6.3.1.6): A=FF C=3F FI=01 saddr daddr flags slot version.
    Discovery d;
    d.saddr = 0x12345678;
    d.daddr = kBroadcastAddr;
    d.slotsCode = 1;
    d.slot = 3;
    expect("xid cmd", hex(xidFrame(true, d, false)), "FF3F0178563412FFFFFFFF010300");
    d.slot = 0xFF;
    d.hints[0] = 0x82;
    d.hints[1] = 0x20;
    d.nickname = "Folio";
    expect("xid final", hex(xidFrame(true, d, true)), "FF3F0178563412FFFFFFFF01FF008220" "00466F6C696F");
    // A Palm's XID response as Linux logs it: hints 82 20 [PDA/Palmtop IrOBEX].
    const Bytes palmRsp{0xFE, 0xBF, 0x01, 0xEF, 0xBE, 0xAD, 0xDE, 0x78, 0x56, 0x34, 0x12, 0x01, 0x02, 0x00,
                        0x82, 0x20, 0x00, 'P', 'a', 'l', 'm', ' ', 'm', '1', '0', '5'};
    Discovery got;
    bool cmd = true;
    expectTrue("xid parse", parseXid(palmRsp, got, cmd) && !cmd);
    expectInt("xid saddr", got.saddr, 0xDEADBEEF);
    expectInt("xid daddr", got.daddr, 0x12345678);
    expectInt("xid hints", got.hints[0] << 8 | got.hints[1], 0x8220);
    expect("xid nickname", got.nickname, "Palm m105");
    // The whole frame on the air, with its FCS, deframes back.
    const Bytes air = sirWrap(palmRsp);
    SirDeframer df;
    df.feed(air.data(), air.size());
    Bytes back;
    expectTrue("xid over sir", df.take(back) && back == palmRsp);
}

// Two stations over a wire that can lose frames (with SIR framing and an
// echo of each frame to its sender, as an IR transceiver may produce).
struct Air {
    double loss = 0;
    std::mt19937 rng{5};
    bool lose() { return loss > 0 && std::uniform_real_distribution<double>(0, 1)(rng) < loss; }
};

template <typename A, typename B>
static uint64_t runPair(A& a, B& b, Air& air, uint64_t limitMs, uint64_t now = 0)
{
    SirDeframer toA, toB;
    auto carry = [&](Bytes& f, SirDeframer& to, SirDeframer& self) {
        const Bytes w = sirWrap(f);
        self.feed(w.data(), w.size());   // echo
        if (!air.lose()) to.feed(w.data(), w.size());
    };
    for (; now < limitMs; now += 5) {
        Bytes f;
        while (a.takeFrame(f)) carry(f, toB, toA);
        while (b.takeFrame(f)) carry(f, toA, toB);
        while (toA.take(f)) a.onFrame(f, now);
        while (toB.take(f)) b.onFrame(f, now);
        a.tick(now);
        b.tick(now);
        if (a.finished() && b.finished()) break;
    }
    return now;
}

struct StationPair {
    irlap::Station s;
    bool finished() const
    {
        return s.state() == irlap::Station::State::Closed || s.state() == irlap::Station::State::Failed;
    }
    bool takeFrame(Bytes& f) { return s.takeFrame(f); }
    void onFrame(const Bytes& f, uint64_t now) { s.onFrame(f, now); }
    void tick(uint64_t now) { s.tick(now); }
};

static void testIrlapLink()
{
    using namespace irlap;
    Station::Config pc, sc;
    pc.role = Station::Role::Primary;
    pc.address = 0x11111111;
    sc.role = Station::Role::Secondary;
    sc.address = 0x22222222;
    sc.nickname = "Palm";
    StationPair p{Station(pc)}, s{Station(sc)};
    p.s.start(0);
    s.s.start(0);
    // Exchange data both ways, then disconnect.
    std::vector<Bytes> toP, toS;
    for (int i = 0; i < 12; i++) {
        p.s.send(Bytes(100, (uint8_t)i));
        s.s.send(Bytes(50 + i, (uint8_t)(0x80 + i)));
    }
    Air air;
    air.loss = 0.2;
    uint64_t now = 0;
    SirDeframer toA, toB;
    for (; now < 120000; now += 5) {
        Bytes f;
        while (p.s.takeFrame(f)) { Bytes w = sirWrap(f); toA.feed(w.data(), w.size()); if (!air.lose()) toB.feed(w.data(), w.size()); }
        while (s.s.takeFrame(f)) { Bytes w = sirWrap(f); toB.feed(w.data(), w.size()); if (!air.lose()) toA.feed(w.data(), w.size()); }
        while (toA.take(f)) p.s.onFrame(f, now);
        while (toB.take(f)) s.s.onFrame(f, now);
        Bytes sdu;
        while (p.s.receive(sdu)) toP.push_back(sdu);
        while (s.s.receive(sdu)) toS.push_back(sdu);
        if (toP.size() == 12 && toS.size() == 12 && p.s.txIdle() && s.s.txIdle() && p.s.state() == Station::State::Connected)
            p.s.disconnect(now);
        p.s.tick(now);
        s.s.tick(now);
        if (p.finished() && s.finished()) break;
    }
    expectTrue("irlap closed", p.s.state() == Station::State::Closed && s.s.state() == Station::State::Closed);
    expectInt("irlap to secondary", (long long)toS.size(), 12);
    expectInt("irlap to primary", (long long)toP.size(), 12);
    bool inOrder = toS.size() == 12 && toP.size() == 12;
    for (int i = 0; inOrder && i < 12; i++) inOrder = toS[i] == Bytes(100, (uint8_t)i) && toP[i] == Bytes(50 + i, (uint8_t)(0x80 + i));
    expectTrue("irlap in order, no duplicates", inOrder);
    expectInt("irlap 9600", p.s.baud(), 9600);
    expect("irlap peer name", p.s.peerName(), "Palm");
    expectTrue("irlap mtu held to the line", p.s.maxInfo() == 256);

    // Nobody there: the primary gives up.
    Station::Config lonely = pc;
    lonely.discoveryRounds = 3;
    Station alone(lonely);
    alone.start(0);
    for (uint64_t t = 0; t < 10000 && alone.state() != Station::State::Failed; t += 10) {
        Bytes f;
        while (alone.takeFrame(f)) {}
        alone.tick(t);
    }
    expect("irlap nobody", alone.error(), "No Palm answered");

    // A secondary answers an SNRM addressed to it with UA and its parameters.
    Station sec(sc);
    sec.start(0);
    Bytes snrm{0xFF, 0x93, 0x11, 0x11, 0x11, 0x11, 0x22, 0x22, 0x22, 0x22, 0x54};
    const Bytes pr = encodeParams(Params());
    snrm.insert(snrm.end(), pr.begin(), pr.end());
    sec.onFrame(snrm, 0);
    Bytes ua;
    expectTrue("ua sent", sec.takeFrame(ua));
    expect("ua head", hex(Bytes(ua.begin(), ua.begin() + 10)), "54732222222211111111");
    // RR poll -> RR response with F; an I-frame gets delivered.
    sec.onFrame(Bytes{0x55, 0x11}, 10);
    Bytes rr;
    expectTrue("rr reply", sec.takeFrame(rr) && hex(rr) == "5411");
    sec.onFrame(Bytes{0x55, 0x10, 0xAA}, 20);   // I(ns 0, nr 0, P)
    Bytes sdu;
    expectTrue("i delivered", sec.receive(sdu) && hex(sdu) == "AA");
    expectTrue("acked with nr 1", sec.takeFrame(rr) && hex(rr) == "5431");
    sec.onFrame(Bytes{0x55, 0x10, 0xAA}, 30);   // the same frame again (our ack was lost)
    expectTrue("duplicate not delivered", !sec.receive(sdu));
    while (sec.takeFrame(rr)) {}               // its RR to that
    sec.onFrame(Bytes{0x55, 0x53}, 40);         // DISC
    expectTrue("disc answered with ua", sec.takeFrame(rr) && hex(rr) == "5473" && sec.state() == Station::State::Closed);
}

// ---------------------------------------------------------------- LMP, IAS
static void testIrlmpIas()
{
    // IrLMP: connect from LSAP 0x10 to the IAS server.
    expect("lmp connect", hex(irlmp::encode(irlmp::connect(0x00, 0x10))), "80100100");
    expect("lmp confirm", hex(irlmp::encode(irlmp::confirm(0x10, 0x00))), "90008100");
    expect("lmp data", hex(irlmp::encode(irlmp::data(0x05, 0x11, Bytes{0x07, 0xAB}))), "051107AB");
    irlmp::Pdu p;
    expectTrue("lmp decode", irlmp::decode(Bytes{0x85, 0x11, 0x01, 0x00, 0x07}, p) && p.control && p.op == irlmp::Connect &&
               p.dlsap == 5 && p.slsap == 0x11 && p.data == Bytes{0x07});

    // IAS GetValueByClass("Device", "DeviceName") as in IrLMP 4.3.
    expect("ias query", hex(ias::query("Device", "DeviceName")), "8406446576696365" "0A4465766963654E616D65");
    std::string cls, attr;
    expectTrue("ias parse query", ias::parseQuery(ias::query("OBEX", "IrDA:TinyTP:LsapSel"), cls, attr) &&
               cls == "OBEX" && attr == "IrDA:TinyTP:LsapSel");
    const ias::Answer lsap = ias::lookup("OBEX:IrXfer", "IrDA:TinyTP:LsapSel", 5, "Folio");
    expect("ias integer response", hex(ias::response(lsap)), "840000010001" "0100000005");
    ias::Answer a;
    expectTrue("ias parse integer", ias::parseResponse(ias::response(lsap), a) && a.rc == 0 && a.integer == 5);
    expectTrue("ias no class", ias::lookup("IrLAN", "x", 5, "F").rc == ias::NoSuchClass);
    expectTrue("ias no attribute", ias::lookup("OBEX", "Parameters", 5, "F").rc == ias::NoSuchAttribute);
    expect("ias failure response", hex(ias::response(ias::lookup("IrLAN", "x", 5, "F"))), "8401");
    // A Palm answering DeviceName with a user string.
    const Bytes devName{0x84, 0x00, 0x00, 0x01, 0x00, 0x00, 0x03, 0x00, 0x04, 'P', 'a', 'l', 'm'};
    expectTrue("ias parse string", ias::parseResponse(devName, a) && a.type == 3 && a.text == "Palm");
    expectTrue("ias truncated", !ias::parseResponse(Bytes{0x84, 0x00, 0x00, 0x01, 0x00, 0x00, 0x01, 0x00}, a));
}

// ----------------------------------------------------------------- TinyTP
static void testTinytp()
{
    Tinytp a, b;
    a.onConnect(b.connectData());
    b.onConnect(a.connectData());
    expectInt("initial credit", a.sendCredit(), Tinytp::kInitialCredit);
    Bytes big(5000, 'x');
    a.write(big);
    Bytes stream, pdu;
    int pdus = 0;
    // a may send 7 PDUs before b grants more.
    while (a.nextPdu(pdu, 100)) { b.onPdu(pdu, stream); pdus++; }
    expectInt("credit stops sender", pdus, 7);
    // b has nothing to say but grants credit when a runs low.
    int grants = 0;
    while (b.nextPdu(pdu, 100)) { a.onPdu(pdu, stream); grants++; }
    expectTrue("credit-only pdu", grants == 1 && pdu.size() == 1 && pdu[0] == 7);
    for (int i = 0; i < 1000 && !a.idle(); i++) {
        while (a.nextPdu(pdu, 100)) b.onPdu(pdu, stream);
        while (b.nextPdu(pdu, 100)) { Bytes s2; a.onPdu(pdu, s2); }
    }
    expectTrue("all data through", a.idle() && stream.size() == big.size());
}

// ------------------------------------------------------------------- OBEX
static void testObex()
{
    using namespace obex;
    // CONNECT as in IrOBEX 3.3.1: 80 0007 10 00 2000.
    Packet c;
    c.code = Connect;
    c.maxPacket = 0x2000;
    expect("obex connect", hex(encode(c, true)), "80000710002000");
    // A PUT with Name "a.txt", Length 5 and End-of-Body "hello".
    Packet put;
    put.code = PutFinal;
    put.headers.push_back(textHeader(Name, "a.txt"));
    put.headers.push_back(u32Header(Length, 5));
    put.headers.push_back(bytesHeader(EndOfBody, str("hello")));
    expect("obex put", hex(encode(put, false)),
           "82001F01000F0061002E007400780074000" "0C300000005490008" "68656C6C6F");
    Packet back;
    expectTrue("obex parse", parse(encode(put, false), false, back) && headerText(*back.find(Name)) == "a.txt" &&
               back.find(Length)->value == 5 && back.find(EndOfBody)->bytes == str("hello"));
    expectTrue("obex bad length", !parse(Bytes{0x82, 0x00, 0x09, 0x49}, false, back));
    expectTrue("obex header overrun", !parse(Bytes{0x82, 0x00, 0x06, 0x49, 0x00, 0x09}, false, back));
    expect("obex latin name", headerText(textHeader(Name, "Caf\xC3\xA9.txt")), "Caf\xC3\xA9.txt");

    // Client and server over a stream cut into odd pieces, with a small max packet.
    Object o;
    o.name = "Grocery list.txt";
    o.creator = fourCC("memo");
    o.body = std::string(3000, 'm');
    Client cl(o, 300);
    Server sv(64 * 1024, 300);
    cl.start();
    Reader toServer(0xFFFF), toClient(0xFFFF);
    Bytes pk;
    bool bad;
    for (int i = 0; i < 200; i++) {
        while (cl.takePacket(pk)) {
            expectTrue("client packet fits", pk.size() <= 300);
            for (size_t k = 0; k < pk.size(); k += 7) toServer.feed(Bytes(pk.begin() + k, pk.begin() + std::min(pk.size(), k + 7)));
        }
        while (toServer.next(pk, bad)) sv.onPacket(pk);
        while (sv.takePacket(pk)) toClient.feed(pk);
        while (toClient.next(pk, bad)) cl.onPacket(pk);
    }
    Object got;
    expectTrue("obex client done", cl.state() == Client::State::Done);
    expectTrue("obex object", sv.takeObject(got) && got.name == o.name && got.body == o.body && got.creator == o.creator);
    expectTrue("obex disconnect", sv.disconnected());

    // Too large: refused with 0xCD; the client stops.
    Object huge;
    huge.name = "big.txt";
    huge.body = std::string(5000, 'x');
    Client c2(huge, 2048);
    Server s2(1000, 2048);
    c2.start();
    for (int i = 0; i < 20; i++) {
        while (c2.takePacket(pk)) s2.onPacket(pk);
        while (s2.takePacket(pk)) c2.onPacket(pk);
    }
    expectInt("obex too large", c2.refusal(), TooLarge);
    expectTrue("obex nothing kept", !s2.takeObject(got) && s2.refused() == 1);
    // A packet claiming a silly length is rejected by the reader.
    Reader r(2048);
    r.feed(Bytes{0x82, 0xFF, 0xFF, 0x00});
    expectTrue("reader bad length", !r.next(pk, bad) && bad);
}

// --------------------------------------------------------------- loopback
static void testLoopback(double loss)
{
    PalmBeam::Config sc, rc;
    sc.mode = PalmBeam::Mode::Send;
    sc.address = 0x0A0B0C0D;
    sc.link.discoveryRounds = 200;
    rc.mode = PalmBeam::Mode::Receive;
    rc.address = 0x01020304;
    rc.nickname = "Palm m105";
    PalmBeam s(sc), r(rc);
    Item it;
    it.kind = Kind::Contact;
    it.contact.first = "J\xC3\xBCrgen";
    it.contact.last = "M\xC3\xBCller";
    it.contact.company = "Acme";
    it.contact.mobile = "555-0101";
    it.contact.address = "1 Main St\nSpringfield";
    it.contact.notes = std::string(1500, 'n');   // several I-frames
    obex::Object o;
    expectTrue("contact object", palm::toObject(it, o));
    s.setObject(o);
    s.start(0);
    r.start(0);
    Air air;
    air.loss = loss;
    SirDeframer toS, toR;
    std::vector<obex::Object> got;
    uint64_t now = 0;
    for (; now < 600000; now += 5) {
        Bytes f;
        while (s.takeFrame(f)) { Bytes w = sirWrap(f); toS.feed(w.data(), w.size()); if (!air.lose()) toR.feed(w.data(), w.size()); }
        while (r.takeFrame(f)) { Bytes w = sirWrap(f); toR.feed(w.data(), w.size()); if (!air.lose()) toS.feed(w.data(), w.size()); }
        while (toS.take(f)) s.onFrame(f, now);
        while (toR.take(f)) r.onFrame(f, now);
        s.tick(now);
        r.tick(now);
        obex::Object x;
        while (r.takeObject(x)) got.push_back(x);
        if (s.finished() && !got.empty() && r.phase() == PalmBeam::Phase::Looking) break;
    }
    char what[64];
    snprintf(what, sizeof what, "loopback %.0f%% loss: sender done", loss * 100);
    expectTrue(what, s.phase() == PalmBeam::Phase::Done);
    if (s.phase() != PalmBeam::Phase::Done) printf("  sender error: %s\n", s.error().c_str());
    snprintf(what, sizeof what, "loopback %.0f%% loss: object", loss * 100);
    expectTrue(what, got.size() == 1 && got[0].body == o.body && got[0].name == o.name);
    snprintf(what, sizeof what, "loopback %.0f%% loss: receiver listens again", loss * 100);
    expectTrue(what, r.phase() == PalmBeam::Phase::Looking && !r.finished());
    if (!got.empty()) {
        const std::vector<Item> items = palm::fromObject(got[0], 0);
        expectTrue("loopback contact back", items.size() == 1 && items[0].contact.last == it.contact.last &&
                   items[0].contact.first == it.contact.first && items[0].contact.mobile == "555-0101" &&
                   items[0].contact.address == it.contact.address);
    }
    expect("loopback peer name", s.peerName(), "Palm m105");
    if (loss == 0) printf("palm: loopback took %.1f s of simulated time at 9600 baud\n", now / 1000.0);

    // Nobody receiving: the sender gives up after its discovery rounds.
    PalmBeam::Config lone = sc;
    lone.link.discoveryRounds = 2;
    PalmBeam alone(lone);
    alone.setObject(o);
    alone.start(0);
    for (uint64_t t = 0; t < 5000 && !alone.finished(); t += 10) {
        Bytes f;
        while (alone.takeFrame(f)) {}
        alone.tick(t);
    }
    expect("palm nobody", alone.error(), "No Palm answered");
}

// ---------------------------------------------------------------- formats
static void testExport()
{
    Contact c;
    c.first = "Ada"; c.last = "Lovelace"; c.company = "Analytical Engines";
    c.mobile = "555-0142"; c.work = "555-0100"; c.email = "ada@example.com";
    c.address = "12 St James's Square\nLondon"; c.notes = "Caf\xC3\xA9 \xE2\x82\xAC"; c.birthday = 18151210;
    expect("vcard", palm::vcard(c),
           "BEGIN:VCARD\r\nVERSION:2.1\r\nN:Lovelace;Ada\r\nORG:Analytical Engines\r\nTEL;WORK;VOICE:555-0100\r\n"
           "TEL;CELL:555-0142\r\nEMAIL;INTERNET:ada@example.com\r\n"
           "ADR;ENCODING=QUOTED-PRINTABLE:;;12 St James's Square=0D=0ALondon;;;;\r\n"
           "BDAY:18151210\r\n"
           "NOTE;CHARSET=ISO-8859-1;ENCODING=QUOTED-PRINTABLE:Caf=E9 =80=0D=0ABirthday: Dec 10, 1815\r\nEND:VCARD\r\n");
    Event e;
    e.title = "Staff meeting"; e.date = 20261218; e.start = 570; e.end = 630; e.repeat = events::Weekly; e.notes = "Room 4";
    expect("vevent", palm::vcalEvent(e),
           "BEGIN:VCALENDAR\r\nVERSION:1.0\r\nBEGIN:VEVENT\r\nDTSTART:20261218T093000\r\nDTEND:20261218T103000\r\n"
           "RRULE:W1 FR #0\r\nDESCRIPTION:Staff meeting\r\nATTACH:Room 4\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n");
    e.allDay = true; e.repeat = events::Yearly; e.notes.clear();
    expect("vevent untimed yearly", palm::vcalEvent(e),
           "BEGIN:VCALENDAR\r\nVERSION:1.0\r\nBEGIN:VEVENT\r\nDTSTART:20261218\r\nRRULE:MD12 18 #0\r\n"
           "DESCRIPTION:Staff meeting\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n");
    Task t;
    t.title = "File taxes"; t.due = 20270415; t.priority = 2; t.notes = "Blue folder";
    expect("vtodo", palm::vcalTodo(t),
           "BEGIN:VCALENDAR\r\nVERSION:1.0\r\nBEGIN:VTODO\r\nDUE:20270415\r\nSTATUS:NEEDS ACTION\r\nPRIORITY:2\r\n"
           "DESCRIPTION:File taxes\r\nATTACH:Blue folder\r\nEND:VTODO\r\nEND:VCALENDAR\r\n");
    expect("memo text", palm::memoText("Groceries\nEggs \xE2\x80\x94 12\n\xE6\x97\xA5"), "Groceries\r\nEggs \x97 12\r\n?\r\n");
    expect("memo name", palm::memoName("Grocery list today\nEggs"), "Grocery list.txt");
    expect("memo name odd", palm::memoName("  /// \nx"), "Memo.txt");
    Item l;
    l.kind = Kind::List;
    l.list.name = "Packing";
    listmath::Item a; a.text = "Socks"; a.qty = 3;
    listmath::Item b; b.text = "Passport"; b.done = true;
    l.list.items = {a, b};
    obex::Object o;
    expectTrue("list as memo", palm::toObject(l, o) && o.body == "Packing\r\n[ ] 3x Socks\r\n[x] Passport\r\n" && o.name == "Packing.txt" &&
               o.creator == obex::fourCC("memo"));
    Item n;
    n.kind = Kind::Note;
    n.note.body = std::string(9000, 'z');
    expectTrue("memo cut to 4 KB", palm::toObject(n, o) && o.body.size() == palm::kMemoBytes + 2);
    n.note.scribble = true;
    expectTrue("scribble not sent", !palm::toObject(n, o));
    Item ct;
    ct.kind = Kind::Contact;
    ct.contact.first = "A very long first name that goes on";
    ct.contact.last = "and on";
    expectTrue("name capped at 32", palm::toObject(ct, o) && o.name.size() <= 32 && o.name.substr(o.name.size() - 4) == ".vcf");
    expect("charset round trip", palm::fromPalmCharset(palm::toPalmCharset("na\xC3\xAFve \xE2\x80\x9Cquote\xE2\x80\x9D \xE2\x82\xAC")),
           "na\xC3\xAFve \xE2\x80\x9Cquote\xE2\x80\x9D \xE2\x82\xAC");
    expect("qp round trip", palm::qpDecode(palm::qpEncode("a=b\r\nc\xE9 ")), "a=b\r\nc\xE9 ");
}

static void testImport()
{
    // As Palm OS Address writes it (no VERSION line; X-PALM-CUSTOM; UID).
    const std::string address =
        "BEGIN:VCARD\r\nN:Smith;Bob\r\nADR:;;1 Main St;Springfield;IL;62701;USA\r\nORG:Acme\r\nTITLE:Engineer\r\n"
        "NOTE;ENCODING=QUOTED-PRINTABLE:Met at the=0D=0Aconference\r\nTEL;WORK;VOICE:555-1212\r\nTEL;HOME;VOICE:555-3434\r\n"
        "TEL;CELL:555-9999\r\nTEL;FAX:555-0000\r\nEMAIL;INTERNET:bob@x.com\r\nX-PALM-CUSTOM;1;Spouse:Alice\r\nUID:8392705\r\nEND:VCARD\r\n";
    std::vector<Item> v = palm::fromText(address, 0);
    expectTrue("palm vcard", v.size() == 1 && v[0].kind == Kind::Contact);
    if (v.size() == 1) {
        const Contact& c = v[0].contact;
        expect("palm vcard name", c.first + "|" + c.last + "|" + c.company, "Bob|Smith|Acme");
        expect("palm vcard phones", c.work + "|" + c.home + "|" + c.mobile, "555-1212|555-3434|555-9999");
        expect("palm vcard address", c.address, "1 Main St\nSpringfield, IL 62701\nUSA");
        expect("palm vcard notes", c.notes, "Met at the\nconference\nTitle: Engineer\nFax: 555-0000\nSPOUSE: Alice");
        expect("palm vcard email", c.email, "bob@x.com");
    }
    // Latin-1 with quoted-printable, as Palm marks non-ASCII.
    v = palm::fromText("BEGIN:VCARD\r\nN;CHARSET=ISO-8859-1;ENCODING=QUOTED-PRINTABLE:M=FCller;J=FCrgen\r\nEND:VCARD\r\n", 0);
    expectTrue("latin-1 name", v.size() == 1 && v[0].contact.last == "M\xC3\xBCller" && v[0].contact.first == "J\xC3\xBCrgen");
    // Raw Latin-1 bytes without a charset.
    v = palm::fromText("BEGIN:VCARD\r\nN:Garc\xED" "a;Jos\xE9\r\nEND:VCARD\r\n", 0);
    expectTrue("raw latin-1", v.size() == 1 && v[0].contact.last == "Garc\xC3\xAD" "a");
    // vCard 3.0 from a phone, UTF-8, TYPE= lists, folded line, two cards.
    v = palm::fromText("BEGIN:VCARD\nVERSION:3.0\nN:\xC3\x85ngstr\xC3\xB6m;Anders;;;\nFN:Anders\nTEL;TYPE=CELL,VOICE:+46 70\nTEL;TYPE=WORK:+46 8\n"
                       "NOTE:Line one\\nline\n  two\nBDAY:--03-14\nEND:VCARD\nBEGIN:VCARD\nVERSION:3.0\nFN:Solo\nEND:VCARD\n", 0);
    expectTrue("vcard 3.0", v.size() == 2 && v[0].contact.last == "\xC3\x85ngstr\xC3\xB6m" && v[0].contact.mobile == "+46 70" &&
               v[0].contact.work == "+46 8" && v[0].contact.notes == "Line one\nline two" && v[0].contact.birthday == 314 &&
               v[1].contact.first == "Solo");

    // Date Book: local time, weekly, DESCRIPTION is the title, ATTACH the note.
    const std::string datebook =
        "BEGIN:VCALENDAR\r\nVERSION:1.0\r\nBEGIN:VEVENT\r\nDTSTART:19991231T093000\r\nDTEND:19991231T103000\r\n"
        "AALARM:19991231T091500\r\nRRULE:W1 FR #0\r\nDESCRIPTION:Staff meeting\r\n"
        "ATTACH;ENCODING=QUOTED-PRINTABLE:Room 4=0D=0ABring slides\r\nUID:12345\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n";
    v = palm::fromText(datebook, 60);
    expectTrue("palm vevent", v.size() == 1 && v[0].kind == Kind::Event);
    if (v.size() == 1) {
        const Event& e = v[0].event;
        expect("palm vevent title", e.title, "Staff meeting");
        expect("palm vevent notes", e.notes, "Room 4\nBring slides");
        expectTrue("palm vevent when", e.date == 19991231 && e.start == 570 && e.end == 630 && !e.allDay && e.repeat == events::Weekly);
    }
    v = palm::fromText("BEGIN:VCALENDAR\r\nVERSION:1.0\r\nBEGIN:VEVENT\r\nDTSTART:20270101\r\nRRULE:MD12 1 #0\r\n"
                       "DESCRIPTION:New Year\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n", 0);
    expectTrue("palm untimed yearly", v.size() == 1 && v[0].event.allDay && v[0].event.repeat == events::Yearly && v[0].event.date == 20270101);
    v = palm::fromText("BEGIN:VCALENDAR\r\nVERSION:1.0\r\nBEGIN:VEVENT\r\nDTSTART:20270105T180000\r\nDTEND:20270105T190000\r\n"
                       "RRULE:MP1 1+ TU 20271231T000000\r\nEXDATE:20270202T180000\r\nDESCRIPTION:Club\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n", 0);
    expectTrue("palm monthly by weekday", v.size() == 1 && v[0].event.repeat == events::None &&
               v[0].event.notes == "Repeats monthly by weekday on the Palm\nSome repeats were skipped on the Palm");
    // A phone's vCalendar: SUMMARY, UTC times (UTC+1 here), DESCRIPTION as the note.
    v = palm::fromText("BEGIN:VCALENDAR\nVERSION:1.0\nBEGIN:VEVENT\nSUMMARY:Flight\nDESCRIPTION:Gate 7\n"
                       "DTSTART:20261231T233000Z\nDTEND:20270101T003000Z\nEND:VEVENT\nEND:VCALENDAR\n", 60);
    expectTrue("utc event", v.size() == 1 && v[0].event.title == "Flight" && v[0].event.notes == "Gate 7" &&
               v[0].event.date == 20270101 && v[0].event.start == 30 && v[0].event.end == 90);

    // To Do.
    const std::string todo =
        "BEGIN:VCALENDAR\r\nVERSION:1.0\r\nBEGIN:VTODO\r\nCATEGORIES:Business\r\nDUE:20000115\r\nSTATUS:NEEDS ACTION\r\n"
        "PRIORITY:2\r\nDESCRIPTION:File taxes\r\nATTACH:Use the blue folder\r\nUID:777\r\nEND:VTODO\r\nEND:VCALENDAR\r\n";
    v = palm::fromText(todo, 0);
    expectTrue("palm vtodo", v.size() == 1 && v[0].kind == Kind::Task && v[0].task.title == "File taxes" && v[0].task.due == 20000115 &&
               v[0].task.priority == 2 && !v[0].task.done && v[0].task.notes == "Use the blue folder");
    v = palm::fromText("BEGIN:VCALENDAR\r\nBEGIN:VTODO\r\nSTATUS:COMPLETED\r\nPRIORITY:1\r\nDESCRIPTION:Done thing\r\nEND:VTODO\r\nEND:VCALENDAR\r\n", 0);
    expectTrue("palm vtodo done", v.size() == 1 && v[0].task.done && v[0].task.due == 0);

    // Memo Pad: Latin-1 text with CRLF.
    v = palm::fromText("Grocery list today\r\nEggs\r\nCr\xE8me fra\xEE" "che\r\n", 0);
    expectTrue("palm memo", v.size() == 1 && v[0].kind == Kind::Note && v[0].note.body == "Grocery list today\nEggs\nCr\xC3\xA8me fra\xC3\xAE" "che");
    // Beam Category: MIME multipart of memos.
    const std::string category =
        "MIME-Version: 1.0\r\nContent-type: multipart/mixed; boundary=\"simple boundary\"\r\n\r\n"
        "--simple boundary\r\n\r\nFirst memo\r\nbody\r\n--simple boundary\r\nContent-Type: Text/plain; charset=ISO-8859-1\r\n\r\n"
        "Second \xE9\r\n--simple boundary--\r\n";
    v = palm::fromText(category, 0);
    expectTrue("palm category", v.size() == 2 && v[0].note.body == "First memo\nbody" && v[1].note.body == "Second \xC3\xA9");
    // An Address category: cards in parts.
    v = palm::fromText("MIME-Version: 1.0\r\nContent-type: multipart/mixed; boundary=\"b\"\r\n\r\n--b\r\n\r\nBEGIN:VCARD\r\nN:A;B\r\nEND:VCARD\r\n"
                       "--b\r\n\r\nBEGIN:VCARD\r\nN:C;D\r\nEND:VCARD\r\n--b--\r\n", 0);
    expectTrue("palm address category", v.size() == 2 && v[1].contact.last == "C");

    // Round trips through our own export.
    Item c;
    c.kind = Kind::Contact;
    c.contact.first = "Gr\xC3\xA1" "ce"; c.contact.last = "Hopper"; c.contact.home = "555-0199"; c.contact.email = "g@x.org";
    c.contact.address = "1 Navy Way\nArlington"; c.contact.notes = "Admiral; COBOL";
    obex::Object o;
    palm::toObject(c, o);
    v = palm::fromObject(o, 0);
    expectTrue("contact round trip", v.size() == 1 && v[0].contact.first == c.contact.first && v[0].contact.home == "555-0199" &&
               v[0].contact.address == c.contact.address && v[0].contact.notes == "Admiral; COBOL" && v[0].contact.email == "g@x.org");
    for (int rep = 0; rep < events::kRepeatCount; rep++) {
        Item e;
        e.kind = Kind::Event;
        e.event.title = "Yoga"; e.event.date = 20270131; e.event.start = 18 * 60; e.event.end = 19 * 60 + 15; e.event.repeat = rep;
        e.event.notes = "Mat";
        palm::toObject(e, o);
        v = palm::fromObject(o, 0);
        expectTrue("event round trip", v.size() == 1 && v[0].event.title == "Yoga" && v[0].event.repeat == rep &&
                   v[0].event.start == e.event.start && v[0].event.end == e.event.end && v[0].event.notes == "Mat");
    }
    Item t;
    t.kind = Kind::Task;
    t.task.title = "Renew passport"; t.task.priority = 4; t.task.due = 20270301; t.task.done = true; t.task.doneOn = 20270210;
    palm::toObject(t, o);
    v = palm::fromObject(o, 0);
    expectTrue("task round trip", v.size() == 1 && v[0].task.title == t.task.title && v[0].task.priority == 4 && v[0].task.done &&
               v[0].task.due == 20270301);
    Item n;
    n.kind = Kind::Note;
    n.note.body = "Gift ideas\nMom: herb garden kit\nSam: puzzle box";
    palm::toObject(n, o);
    v = palm::fromObject(o, 0);
    expectTrue("note round trip", v.size() == 1 && v[0].note.body == n.note.body);
}

static void testHostileImport()
{
    // Nothing usable.
    expectTrue("empty", palm::fromText("", 0).empty());
    expectTrue("blank memo", palm::fromText("\r\n  \r\n", 0).empty());
    expectTrue("card without a name", palm::fromText("BEGIN:VCARD\r\nTEL:1\r\nEND:VCARD\r\n", 0).empty());
    expectTrue("event without a date", palm::fromText("BEGIN:VEVENT\r\nDESCRIPTION:x\r\nDTSTART:2026\r\nEND:VEVENT\r\n", 0).empty());
    expectTrue("event bad date", palm::fromText("BEGIN:VEVENT\r\nDTSTART:20261340T250000\r\nEND:VEVENT\r\n", 0).empty());
    // Unterminated blocks, binary junk, huge input.
    std::vector<Item> v = palm::fromText("BEGIN:VCARD\r\nN:Open;Ended\r\n", 0);
    expectTrue("unterminated card", v.size() == 1 && v[0].contact.last == "Open");
    std::string junk;
    std::mt19937 rng(9);
    for (int i = 0; i < 3000; i++) junk += (char)rng();
    v = palm::fromText(junk, 0);
    for (const Item& x : v) expectTrue("junk sane", x.kind == Kind::Note && x.note.body.size() <= kMaxNoteBytes);
    expectTrue("too big", palm::fromText(std::string(kMaxItemBytes + 1, 'a'), 0).empty());
    // Very many cards are capped.
    std::string many;
    for (int i = 0; i < 300; i++) many += "BEGIN:VCARD\r\nN:P" + std::to_string(i) + ";Q\r\nEND:VCARD\r\n";
    expectInt("cards capped", (long long)palm::fromText(many, 0).size(), palm::kMaxItemsPerObject);
    // Long fields are cut, control characters dropped.
    v = palm::fromText("BEGIN:VCARD\r\nN:" + std::string(5000, 'L') + ";\x01\x02" "First\r\nEND:VCARD\r\n", 0);
    expectTrue("long name cut", v.size() == 1 && v[0].contact.last.size() == 100 && v[0].contact.first == "First");
    // Nested multipart bombs stop.
    std::string bomb = "MIME-Version: 1.0\r\nContent-type: multipart/mixed; boundary=\"x\"\r\n\r\n--x\r\n\r\n";
    bomb += bomb + bomb + "hello\r\n--x--\r\n";
    palm::fromText(bomb, 0);
    // Fuzzed Palm samples never crash.
    const std::string base = "BEGIN:VCALENDAR\r\nVERSION:1.0\r\nBEGIN:VEVENT\r\nDTSTART:19991231T093000\r\nRRULE:W1 FR #0\r\n"
                             "DESCRIPTION;ENCODING=QUOTED-PRINTABLE:A=0D=0AB=\r\nC\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n";
    for (int i = 0; i < 5000; i++) {
        std::string m = base;
        for (int k = 0; k < 4; k++) m[rng() % m.size()] = (char)rng();
        for (const Item& x : palm::fromText(m, (int)(rng() % 1440) - 720))
            expectTrue("fuzz sane", x.kind != Kind::Event || validDate(x.event.date));
    }
    // Hostile OBEX/IrLAP bytes into a receiving PalmBeam never crash it.
    PalmBeam::Config rc;
    rc.mode = PalmBeam::Mode::Receive;
    PalmBeam r(rc);
    r.start(0);
    for (int i = 0; i < 20000; i++) {
        Bytes f(rng() % 40);
        for (auto& c : f) c = (uint8_t)rng();
        if (f.size() > 1 && i % 3 == 0) f[0] = 0x55 | 1;
        r.onFrame(f, (uint64_t)i);
        Bytes out;
        while (r.takeFrame(out)) {}
        r.tick((uint64_t)i);
    }
    expectTrue("palm receiver survives junk", !r.finished());
}

// ------------------------------------------------------------ Note Pad
// A record laid out by hand as a Palm's Note Pad writes it (not with build()).
static std::string handRecord(const std::string& name, uint32_t type, bool alarm = false)
{
    std::string r;
    auto p16 = [&](int v) { r += (char)(v >> 8 & 0xFF); r += (char)(v & 0xFF); };
    auto p32 = [&](uint32_t v) { p16((int)(v >> 16)); p16((int)(v & 0xFFFF)); };
    const int date[7] = {5, 30, 10, 17, 12, 2026, 0};
    for (int k = 0; k < 2; k++) for (int v : date) p16(v);
    p16(0x01 | (name.empty() ? 0 : 0x02) | (alarm ? 0x04 : 0));
    if (alarm) for (int v : date) p16(v);
    if (!name.empty()) { r += name; r += '\0'; if ((name.size() + 1) & 1) r += '\0'; }
    // 152 x 4: row 0 starts with 4 black pixels, row 3 has 8 at x = 8..15.
    const uint8_t pairs[] = {1, 0xF0, 19, 0, 20, 0, 20, 0, 1, 0, 1, 0xFF, 18, 0};
    std::string data(reinterpret_cast<const char*>(pairs), sizeof pairs);
    if (type == 0) { data.assign(80, '\0'); data[0] = (char)0xF0; data[61] = (char)0xFF; }
    p32(20 + (uint32_t)data.size()); p32(152); p32(4); p32(1); p32(type); p32((uint32_t)data.size());
    return r + data;
}

static int inkStrokes(const std::string& ink)
{
    if (ink.size() < 7 || ink.compare(0, 4, "SCB2") != 0) return -1;
    return (uint8_t)ink[5] | (uint8_t)ink[6] << 8;
}

static void testNotePad()
{
    notepad::Image img;
    std::string why;
    expectTrue("notepad parses", notepad::parse(handRecord("Map", 1), img, &why));
    expect("notepad title", img.title, "Map");
    expectInt("notepad width", img.width, 152);
    expectInt("notepad row bytes", img.rowBytes, 20);
    expectInt("notepad height", img.height, 4);
    expectTrue("notepad pixels", img.black(0, 0) && img.black(3, 0) && !img.black(4, 0) && img.black(8, 3) &&
                                     img.black(15, 3) && !img.black(16, 3) && !img.black(0, 1));
    expectTrue("notepad odd title padding", notepad::parse(handRecord("Ab", 1), img) && img.title == "Ab" && img.black(0, 0));
    expectTrue("notepad untitled", notepad::parse(handRecord("", 1), img) && img.title.empty());
    expectTrue("notepad with alarm", notepad::parse(handRecord("A", 1, true), img) && img.black(9, 3));
    expectTrue("notepad uncompressed", notepad::parse(handRecord("Map", 0), img) && img.black(0, 0) && img.black(8, 3));
    expectTrue("notepad png refused", !notepad::parse(handRecord("Map", 2), img, &why) && why.find("PNG") != std::string::npos);
    std::string cut = handRecord("Map", 1);
    cut.resize(cut.size() - 3);
    expectTrue("notepad cut short", !notepad::parse(cut, img));

    // From the Palm: a scribble note, never a note of junk.
    obex::Object o;
    o.name = "Map";
    o.body = handRecord("Map", 1);
    std::vector<Item> v = palm::fromObject(o, 0);
    expectInt("notepad object -> one item", (long long)v.size(), 1);
    if (v.size() == 1) {
        expectTrue("notepad item is a scribble", v[0].kind == Kind::Note && v[0].note.scribble && v[0].note.body == "Map");
        expectInt("notepad ink strokes (one per run)", inkStrokes(v[0].ink), 2);
        expect("notepad summary", summary(v[0]), "a scribble (handwritten note)");
        // And across to another 3DS, ink and all.
        Item back;
        expectTrue("scribble json round trip", fromJson(toJson(v[0]), back) && back.note.scribble && back.ink == v[0].ink &&
                                                   back.note.body == "Map");
    }
    o.body = std::string("\x01\x02\0junk binary\xFF", 16);
    expectTrue("other binary refused", palm::fromObject(o, 0).empty());

    // To the Palm: ink drawn into a Note Pad picture, read back the same.
    Item sc;
    sc.kind = Kind::Note;
    sc.note.scribble = true;
    sc.note.body = "Route";
    sc.note.modified = 1797503400000LL;   // 2026-12-17
    sc.ink = v.empty() ? "" : v[0].ink;
    obex::Object out;
    expectTrue("scribble to Palm", palm::toObject(sc, out));
    expectTrue("scribble goes to Note Pad", out.creator == obex::fourCC("npad") && out.name == "Route.npad");
    notepad::Image again;
    expectTrue("our record parses", notepad::parse(out.body, again, &why));
    expect("our record title", again.title, "Route");
    expectInt("our record width", again.width, notepad::kPalmW);
    expectInt("our record date", again.created.year * 10000 + again.created.month * 100 + again.created.day, 20261217);
    notepad::Image direct;
    notepad::imageFromInk(sc.ink, direct);
    expectTrue("our record keeps the picture", again.bits == direct.bits);
    int blacks = 0;
    for (int y = 0; y < again.height; y++) for (int x = 0; x < again.width; x++) blacks += again.black(x, y);
    // Palm -> scribble -> Palm gives back the very same pixels.
    notepad::Image orig;
    notepad::parse(handRecord("Map", 1), orig);
    bool same = blacks == 12;
    for (int y = 0; y < orig.height; y++)
        for (int x = 0; x < orig.width; x++) same = same && orig.black(x, y) == again.black(x, y);
    expectTrue("palm -> scribble -> palm is exact", same);
    Item bad = sc;
    bad.ink = "SCB2";
    expectTrue("broken ink isn't sent", !palm::toObject(bad, out));
    // A plain JSON scribble without ink is refused.
    Item noInk;
    expectTrue("scribble without ink refused",
               !fromJson("{\"folio\":\"beam\",\"v\":1,\"type\":\"note\",\"item\":{\"body\":\"x\",\"scribble\":true}}", noInk));

    // A full-height Note Pad page (taller than half a scribble page) also
    // comes back the same size: lines, a dot and a filled block.
    notepad::Image tall;
    tall.width = 152; tall.height = 130; tall.rowBytes = 20;
    tall.bits.assign(20 * 130, 0);
    auto set = [&](int x, int y) { tall.bits[(size_t)y * 20 + x / 8] |= (uint8_t)(0x80 >> (x & 7)); };
    for (int x = 10; x < 140; x++) set(x, 20);
    for (int y = 30; y < 120; y++) set(75, y);
    for (int k = 0; k < 90; k++) set(20 + k, 35 + k);
    set(5, 5);
    for (int y = 100; y < 110; y++) for (int x = 120; x < 140; x++) set(x, y);
    notepad::Image tallIn, tallBack;
    expectTrue("tall page parses", notepad::parse(notepad::build(tall, {2026, 12, 17, 9, 0, 0}), tallIn) && tallIn.height == 130);
    expectTrue("tall page to ink and back", notepad::imageFromInk(notepad::inkFromImage(tallIn, 0xFF000000u), tallBack) &&
                                                tallBack.width == 152 && tallBack.height == 130);
    int both = 0, either = 0;
    for (int y = 0; y < 130; y++)
        for (int x = 0; x < 152; x++) {
            both += tall.black(x, y) && tallBack.black(x, y);
            either += tall.black(x, y) || tallBack.black(x, y);
        }
    printf("palm: tall page round trip, %d of %d pixels agree\n", both, either);
    expectTrue("tall page keeps its shape (90%+ of pixels)", either > 0 && both * 10 >= either * 9);

    // Hostile records never crash.
    std::mt19937 rng(7);
    for (int i = 0; i < 3000; i++) {
        std::string r = handRecord("Map", 1);
        for (int k = 0; k < 6; k++) r[rng() % r.size()] = (char)rng();
        if (rng() % 3 == 0) r.resize(rng() % r.size());
        notepad::parse(r, img);
        o.body = r;
        palm::fromObject(o, 0);
    }
    expectTrue("notepad fuzz survived", true);
}

// ------------------------------------------------- several in one beam
static size_t count(const std::string& hay, const std::string& needle)
{
    size_t n = 0;
    for (size_t at = hay.find(needle); at != std::string::npos; at = hay.find(needle, at + 1)) n++;
    return n;
}

static void testCategory()
{
    std::vector<Item> people;
    const char* const names[][2] = {{"Ada", "Lovelace"}, {"Grace", "Hopper"}, {"J\xC3\xBCrgen", "M\xC3\xBCller"}};
    for (auto& n : names) {
        Item c;
        c.kind = Kind::Contact;
        c.contact.first = n[0];
        c.contact.last = n[1];
        c.contact.mobile = "555-0101";
        people.push_back(c);
    }
    obex::Object o;
    expectTrue("category contacts", palm::toCategoryObject(people, "All contacts", o));
    expectTrue("category contacts: multipart", o.body.compare(0, 18, "MIME-Version: 1.0\r") == 0 &&
               count(o.body, "--simple boundary\r\nContent-type: text/x-vCard\r\n\r\nBEGIN:VCARD") == 3 &&
               o.body.size() > 21 && o.body.compare(o.body.size() - 21, 21, "--simple boundary--\r\n") == 0);
    expectTrue("category contacts: to Address", o.creator == obex::fourCC("addr") && o.name == "All contacts.vcf");
    std::vector<Item> back = palm::fromObject(o, 0);
    expectTrue("category contacts back", back.size() == 3 && back[0].contact.last == "Lovelace" &&
               back[2].contact.first == "J\xC3\xBCrgen" && back[1].contact.mobile == "555-0101");

    // Notes and lists go to Memo Pad together.
    std::vector<Item> memos(3);
    memos[0].kind = Kind::Note;
    memos[0].note.body = "Groceries\nEggs";
    memos[1].kind = Kind::Note;
    memos[1].note.body = "Second";
    memos[2].kind = Kind::List;
    memos[2].list.name = "Packing";
    listmath::Item socks;
    socks.text = "Socks";
    memos[2].list.items.push_back(socks);
    expectTrue("category memos", palm::toCategoryObject(memos, "Notes in Personal", o) && o.creator == obex::fourCC("memo") &&
               o.name == "Notes in Personal.txt" && count(o.body, "Content-type: text/plain") == 3);
    back = palm::fromObject(o, 0);
    expectTrue("category memos back", back.size() == 3 && back[0].note.body == "Groceries\nEggs" &&
               back[2].note.body == "Packing\n[ ] Socks");

    // Events: one vCalendar with every VEVENT.
    std::vector<Item> evs(2);
    evs[0].kind = evs[1].kind = Kind::Event;
    evs[0].event.title = "Dentist";
    evs[0].event.date = 20261218;
    evs[0].event.start = 600;
    evs[0].event.end = 660;
    evs[1].event.title = "Holiday";
    evs[1].event.date = 20261224;
    evs[1].event.allDay = true;
    expectTrue("category events", palm::toCategoryObject(evs, "All events", o) && o.creator == obex::fourCC("date") &&
               count(o.body, "BEGIN:VCALENDAR") == 1 && count(o.body, "END:VCALENDAR") == 1 && count(o.body, "BEGIN:VEVENT") == 2);
    back = palm::fromObject(o, 0);
    expectTrue("category events back", back.size() == 2 && back[0].event.title == "Dentist" && back[0].event.start == 600 &&
               back[1].event.date == 20261224 && back[1].event.allDay);
    std::vector<Item> todos(2);
    todos[0].kind = todos[1].kind = Kind::Task;
    todos[0].task.title = "File taxes";
    todos[1].task.title = "Call mum";
    todos[1].task.due = 20270101;
    expectTrue("category to-dos", palm::toCategoryObject(todos, "To-dos", o) && count(o.body, "BEGIN:VTODO") == 2 &&
               count(o.body, "BEGIN:VCALENDAR") == 1);
    back = palm::fromObject(o, 0);
    expectTrue("category to-dos back", back.size() == 2 && back[1].task.title == "Call mum" && back[1].task.due == 20270101);

    // What can't go in one beam.
    std::vector<Item> mixed{people[0], evs[0]};
    expectTrue("category mixed refused", !palm::toCategoryObject(mixed, "x", o));
    std::vector<Item> drawing = memos;
    drawing[1].note.scribble = true;
    expectTrue("category scribble refused", !palm::toCategoryObject(drawing, "x", o));
    std::vector<Item> lots(palm::kMaxItemsPerObject + 1, people[0]);
    expectTrue("category too many", !palm::toCategoryObject(lots, "x", o));
    std::vector<Item> big(20, memos[0]);
    for (Item& m : big) m.note.body = std::string(3990, 'q');
    expectTrue("category too big", !palm::toCategoryObject(big, "x", o));
    expectTrue("category one is plain", palm::toCategoryObject(std::vector<Item>{people[1]}, "x", o) &&
               o.body.compare(0, 11, "BEGIN:VCARD") == 0);

    // Over the air to our own Palm receiver, as one object.
    PalmBeam::Config sc, rc;
    sc.mode = PalmBeam::Mode::Send;
    sc.address = 0x0A0B0C0E;
    sc.link.discoveryRounds = 200;
    rc.mode = PalmBeam::Mode::Receive;
    rc.address = 0x01020305;
    PalmBeam s(sc), r(rc);
    std::vector<Item> many;
    for (int i = 0; i < 40; i++) {
        Item c = people[i % 3];
        c.contact.notes = "Guest " + std::to_string(i);
        many.push_back(c);
    }
    expectTrue("category 40 contacts", palm::toCategoryObject(many, "All contacts", o));
    s.setObject(o);
    s.start(0);
    r.start(0);
    SirDeframer toS, toR;
    std::vector<obex::Object> got;
    for (uint64_t now = 0; now < 900000; now += 5) {
        Bytes f;
        while (s.takeFrame(f)) { Bytes w = sirWrap(f); toS.feed(w.data(), w.size()); toR.feed(w.data(), w.size()); }
        while (r.takeFrame(f)) { Bytes w = sirWrap(f); toR.feed(w.data(), w.size()); toS.feed(w.data(), w.size()); }
        while (toS.take(f)) s.onFrame(f, now);
        while (toR.take(f)) r.onFrame(f, now);
        s.tick(now);
        r.tick(now);
        obex::Object x;
        while (r.takeObject(x)) got.push_back(x);
        if (s.finished() && !got.empty()) break;
    }
    expectTrue("category beam: sent", s.phase() == PalmBeam::Phase::Done);
    expectTrue("category beam: one object", got.size() == 1 && got[0].body == o.body);
    if (!got.empty()) {
        back = palm::fromObject(got[0], 0);
        expectTrue("category beam: 40 back", back.size() == 40 && back[39].contact.notes == "Guest 39");
    }
}

int main()
{
    testIrlapFrames();
    testIrlapLink();
    testIrlmpIas();
    testTinytp();
    testObex();
    testLoopback(0);
    testLoopback(0.15);
    testExport();
    testImport();
    testHostileImport();
    testNotePad();
    testCategory();
    if (fails) {
        printf("palm: %d failure(s)\n", fails);
        return 1;
    }
    printf("palm: all tests passed\n");
    return 0;
}
