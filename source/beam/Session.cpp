#include "beam/Session.hpp"

#include <cstdio>
#include <cstring>
#include <memory>

#include "beam/FolioLink.hpp"
#include "beam/IrPort.hpp"
#include "beam/PalmBeam.hpp"
#include "beam/PalmFormats.hpp"
#include "beam/Sha256.hpp"
#include "beam/Uds.hpp"
#include "core/Crypto.hpp"

namespace beam {

namespace {
uint64_t nowMs() { return osGetTime(); }
void sleepMs(int ms) { svcSleepThread((s64)ms * 1000000LL); }

} // namespace

// Nonces come from a seed drawn on the main thread in launch() (ps: is not
// shared with the worker), stretched with SHA-256 and a counter.
std::vector<uint8_t> Session::nonce()
{
    std::vector<uint8_t> in = seed_;
    const uint32_t n = ++nonceCount_;
    for (int i = 0; i < 4; i++) in.push_back((uint8_t)(n >> (8 * i)));
    const auto d = sha256(in.data(), in.size());
    return std::vector<uint8_t>(d.begin(), d.begin() + 16);
}

Session::Session()
{
    LightLock_Init(&lock_);
    aptHook(&hook_, aptHookFn, this);
}

Session::~Session()
{
    stop();
    aptUnhook(&hook_);
}

void Session::aptHookFn(APT_HookType hook, void* param)
{
    Session* s = (Session*)param;
    if ((hook == APTHOOK_ONSUSPEND || hook == APTHOOK_ONSLEEP || hook == APTHOOK_ONEXIT) && s->thread_) {
        s->stop();
        s->stoppedByApt_ = true;
    }
}

bool Session::takeStoppedByApt() { return stoppedByApt_.exchange(false); }

std::string Session::consoleName()
{
    std::string name;
    if (R_SUCCEEDED(cfguInit())) {
        u16 raw[0x1C / 2 + 1] = {0};
        if (R_SUCCEEDED(CFGU_GetConfigInfoBlk2(0x1C, 0x000A0000, raw))) {
            raw[0x1C / 2] = 0;
            uint8_t out[64] = {0};
            const ssize_t len = utf16_to_utf8(out, raw, sizeof out - 1);
            if (len > 0) name.assign((const char*)out, (size_t)len);
        }
        cfguExit();
    }
    // Control characters and the like out; a sensible default.
    std::string clean;
    for (char c : name) if ((unsigned char)c >= 0x20) clean += c;
    return clean.empty() ? "Folio" : clean.substr(0, 30);
}

std::string Session::newCode()
{
    const std::vector<uint8_t> r = crypto::randomBytes(8);
    uint64_t v = 0;
    for (uint8_t b : r) v = v << 8 | b;
    if (r.empty()) v = osGetTime() * 2654435761u;
    char s[8];
    snprintf(s, sizeof s, "%06u", (unsigned)(v % 1000000));
    return s;
}

bool Session::startSend(Transport t, const Item& item, const std::string& code)
{
    return startSend(t, std::vector<Item>{item}, code);
}

bool Session::startSend(Transport t, const std::vector<Item>& items, const std::string& code, const std::string& name)
{
    stop();
    transport_ = t;
    sending_ = true;
    items_ = items;
    code_ = code;
    bundleName_ = name;
    return launch();
}

bool Session::startReceive(Transport t, const std::string& code, int utcOffset)
{
    stop();
    transport_ = t;
    sending_ = false;
    code_ = code;
    utcOffset_ = utcOffset;
    return launch();
}

bool Session::launch()
{
    name_ = consoleName();
    seed_ = crypto::randomBytes(32);
    seed_.resize(32, 0x33);
    nonceCount_ = 0;
    {
        LightLock_Lock(&lock_);
        status_ = Status();
        status_.phase = Phase::Looking;
        incoming_.clear();
        LightLock_Unlock(&lock_);
    }
    decision_ = -1;
    quit_ = false;
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    // Below the UI, on its core (like Transfer's worker): it runs while the
    // UI waits for the next frame.
    thread_ = threadCreate(main, this, 64 * 1024, prio + 1, -2, false);
    if (!thread_) {
        set(Phase::Failed, "Couldn't start");
        return false;
    }
    return true;
}

void Session::stop()
{
    if (!thread_) return;
    quit_ = true;
    threadJoin(thread_, U64_MAX);
    threadFree(thread_);
    thread_ = nullptr;
    LightLock_Lock(&lock_);
    if (status_.phase != Phase::Done && status_.phase != Phase::Failed) status_.phase = Phase::Cancelled;
    LightLock_Unlock(&lock_);
}

Session::Status Session::status() const
{
    LightLock_Lock(&lock_);
    Status s = status_;
    LightLock_Unlock(&lock_);
    return s;
}

bool Session::takeIncoming(Incoming& out)
{
    LightLock_Lock(&lock_);
    const bool any = !incoming_.empty();
    if (any) {
        out = std::move(incoming_.front());
        incoming_.pop_front();
    }
    LightLock_Unlock(&lock_);
    return any;
}

void Session::decide(bool accept) { decision_ = accept ? 1 : 0; }

void Session::set(Phase p, const std::string& error)
{
    LightLock_Lock(&lock_);
    status_.phase = p;
    if (!error.empty()) status_.error = error;
    LightLock_Unlock(&lock_);
}

void Session::main(void* self) { ((Session*)self)->run(); }

void Session::run()
{
    if (transport_ == Transport::Palm) runPalm(sending_);
    else runFolio(sending_);
}

// ------------------------------------------------------------ Folio <-> Folio
void Session::runFolio(bool sending)
{
    const bool wireless = transport_ == Transport::Wireless;
    UdsLink uds;
    IrPort ir;
    SirDeframer deframer;
    CodeKeys keys;
    if (wireless) {
        keys = deriveCodeKeys(code_);
        if (sending && !uds.host(keys.passphrase, name_)) { set(Phase::Failed, uds.error()); return; }
    } else if (!ir.open(IrPort::Bps96000)) {
        set(Phase::Failed, ir.error());
        return;
    }

    auto makeLink = [&]() {
        FolioLink::Config c;
        c.role = sending ? FolioLink::Role::Sender : FolioLink::Role::Receiver;
        c.useCode = wireless;
        c.authKey = keys.authKey;
        c.nonce = nonce();
        c.name = name_;
        c.chunk = wireless ? 1024 : 480;
        c.rtoMs = wireless ? 300 : 900;   // IR: a 0.5 KB frame takes ~55 ms at 96 kbps, plus turnaround
        c.maxRetries = wireless ? 30 : 20;
        c.maxItems = kMaxItemsPerSession;
        c.maxItemBytes = kMaxItemBytes;
        return std::unique_ptr<FolioLink>(new FolioLink(c));
    };

    // The wireless receiver first finds the sender's network (the code is
    // its passphrase).
    if (wireless && !sending) {
        int tries = 0, missed = 0;
        while (!quit_) {
            bool saw = false;
            if (uds.join(keys.passphrase, saw)) break;
            if (saw && ++missed >= 3) {
                LightLock_Lock(&lock_);
                status_.wrongCode = true;
                LightLock_Unlock(&lock_);
            }
            if (++tries % 5 == 0) uds.close();   // a fresh start now and then
            for (int i = 0; i < 25 && !quit_; i++) sleepMs(20);
        }
        if (quit_) return;
        set(Phase::Linked);
    }

    std::unique_ptr<FolioLink> link = makeLink();
    if (sending) {
        if (items_.size() == 1) link->queue((uint8_t)items_[0].kind, toJson(items_[0]));
        else if (!items_.empty()) link->queue(kBundleKind, toBundle(items_));
        link->finish();
    }
    link->start(nowMs());
    uint64_t finishedAt = 0;
    int received = 0;
    uint8_t buf[1024];

    while (!quit_) {
        const uint64_t now = nowMs();
        Bytes p;
        if (wireless) {
            while (uds.receive(p)) link->onPacket(p.data(), p.size(), now);
        } else {
            size_t n;
            while ((n = ir.read(buf, sizeof buf)) > 0) deframer.feed(buf, n);
            while (deframer.take(p)) link->onPacket(p.data(), p.size(), now);
        }
        const int d = decision_.exchange(-1);
        if (d >= 0) link->decide(d == 1);
        link->tick(now);
        while (link->takePacket(p)) {
            if (wireless) uds.send(p);
            else {
                const Bytes w = sirWrap(p, 2);
                ir.write(w.data(), w.size());
            }
        }
        uint8_t kind;
        std::string payload;
        if (link->takeItem(kind, payload)) {
            Incoming in;
            in.from = link->peerName();
            int unreadable = 0;
            if (kind == kBundleKind) {
                fromBundle(payload, in.items, &unreadable);
            } else {
                Item it;
                std::string why;
                if (fromJson(payload, it, &why) && (uint8_t)it.kind == kind) in.items.push_back(std::move(it));
            }
            in.unreadable = unreadable;
            payload.clear();
            payload.shrink_to_fit();
            const bool readable = !in.items.empty();
            LightLock_Lock(&lock_);
            if (!readable) {
                status_.error = "Something arrived that Folio couldn't read";
            } else {
                incoming_.push_back(std::move(in));
                received++;
            }
            LightLock_Unlock(&lock_);
            if (!readable) link->decide(false);
        }

        // Status for the screen.
        {
            Phase ph;
            switch (link->phase()) {
            case FolioLink::Phase::Waiting: ph = Phase::Looking; break;
            case FolioLink::Phase::Handshake:
            case FolioLink::Phase::Linked: ph = Phase::Linked; break;
            case FolioLink::Phase::Sending: ph = Phase::Transferring; break;
            case FolioLink::Phase::Deciding: ph = sending ? Phase::Waiting : Phase::Transferring; break;
            case FolioLink::Phase::Done: ph = Phase::Done; break;
            case FolioLink::Phase::Failed: ph = Phase::Failed; break;
            default: ph = Phase::Cancelled; break;
            }
            LightLock_Lock(&lock_);
            status_.phase = ph;
            status_.peer = link->peerName();
            if (link->finished() && link->phase() != FolioLink::Phase::Done) status_.error = link->error();
            else if (!link->error().empty() && sending) status_.error = link->error();
            status_.done = link->bytesDone();
            status_.total = link->bytesTotal();
            status_.accepted = link->accepted();
            status_.declined = link->declined();
            status_.refused = link->refused();
            status_.received = received;
            LightLock_Unlock(&lock_);
        }

        if (link->finished()) {
            if (!finishedAt) finishedAt = now;
            // Infrared receivers keep listening for the next sender; others
            // stop once the last frames (a goodbye, a cancel) are out.
            if (!wireless && !sending && now - finishedAt > 1500) {
                link = makeLink();
                link->start(now);
                finishedAt = 0;
                deframer.reset();
                LightLock_Lock(&lock_);
                if (status_.phase == Phase::Done || status_.phase == Phase::Failed) status_.phase = Phase::Looking;
                status_.peer.clear();
                LightLock_Unlock(&lock_);
                continue;
            }
            if (now - finishedAt > 800) break;
        }
        sleepMs(wireless ? 4 : 2);
    }
    if (quit_ && !link->finished()) {   // tell the other side we're gone
        link->cancel(nowMs());
        Bytes p;
        while (link->takePacket(p)) {
            if (wireless) uds.send(p);
            else { const Bytes w = sirWrap(p, 2); ir.write(w.data(), w.size()); }
        }
        sleepMs(50);
    }
}

// --------------------------------------------------------------------- Palm
void Session::runPalm(bool sending)
{
    IrPort ir;
    if (!ir.open(IrPort::Bps9600)) { set(Phase::Failed, ir.error()); return; }
    PalmBeam::Config c;
    c.mode = sending ? PalmBeam::Mode::Send : PalmBeam::Mode::Receive;
    const std::vector<uint8_t> r = nonce();
    c.address = (uint32_t)r[0] | (uint32_t)r[1] << 8 | (uint32_t)r[2] << 16 | (uint32_t)r[3] << 24;
    if (c.address == 0 || c.address == 0xFFFFFFFF) c.address = 0x2A3D5F01;
    c.connAddr = (uint8_t)((r[4] % 0x7D + 1) << 1);
    c.nickname = name_.substr(0, 20);
    c.maxObject = kMaxItemBytes;
    c.maxObjects = kMaxItemsPerSession;
    PalmBeam palm(c);
    if (sending) {
        obex::Object o;
        const bool ok = items_.size() == 1 ? palm::toObject(items_[0], o) : palm::toCategoryObject(items_, bundleName_, o);
        if (!ok) {
            set(Phase::Failed, items_.size() == 1 ? "This can't be sent to a Palm" : "Too much for one beam to a Palm");
            return;
        }
        palm.setObject(o);
    }
    palm.start(nowMs());
    SirDeframer deframer(2048 + 16);
    uint8_t buf[1024];
    uint64_t finishedAt = 0, lastRx = 0;
    int palmFrames = 0;

    while (!quit_) {
        uint64_t now = nowMs();
        size_t n;
        while ((n = ir.read(buf, sizeof buf)) > 0) { deframer.feed(buf, n); lastRx = now; }
        Bytes f;
        while (deframer.take(f)) {
            if (!f.empty() && !(f[0] & 1)) palmFrames++;   // a reply (ours are commands)
            palm.onFrame(f, now);
        }
        palm.tick(now);
        bool first = true;
        while (palm.takeFrame(f)) {
            // The Palm needs a moment after its last frame before it can hear us.
            if (first && lastRx) {
                const int waitUs = palm.minTurnaroundUs();
                const uint64_t since = nowMs() - lastRx;
                if ((uint64_t)waitUs / 1000 + 1 > since) sleepMs((int)(waitUs / 1000 + 1 - since));
            }
            first = false;
            const Bytes w = sirWrap(f, palm.extraBofs());
            ir.write(w.data(), w.size());
        }
        obex::Object o;
        while (palm.takeObject(o)) {
            Incoming in;
            in.fromPalm = true;
            in.from = palm.peerName().empty() ? "a Palm" : palm.peerName();
            in.items = palm::fromObject(o, utcOffset_);
            LightLock_Lock(&lock_);
            if (in.items.empty()) status_.error = "The Palm sent something Folio can't read (" + o.name.substr(0, 40) + ")";
            else incoming_.push_back(std::move(in));
            LightLock_Unlock(&lock_);
        }
        {
            Phase ph;
            switch (palm.phase()) {
            case PalmBeam::Phase::Looking: ph = Phase::Looking; break;
            case PalmBeam::Phase::Connected: ph = Phase::Linked; break;
            case PalmBeam::Phase::Transferring: ph = Phase::Transferring; break;
            case PalmBeam::Phase::Done: ph = Phase::Done; break;
            case PalmBeam::Phase::Failed: ph = Phase::Failed; break;
            default: ph = Phase::Cancelled; break;
            }
            LightLock_Lock(&lock_);
            status_.phase = ph;
            status_.peer = palm.peerName();
            if (palm.phase() == PalmBeam::Phase::Failed) {
                status_.error = palm.error();
                // What the infrared port heard, to tell "nothing arrived"
                // from "something arrived we couldn't read" on hardware.
                if (palmFrames == 0)
                    status_.error += ir.heard() == 0 ? " (the 3DS heard nothing)"
                                                     : " (the 3DS heard " + std::to_string(ir.heard()) + " bytes, no reply)";
            }
            status_.done = palm.bytesDone();
            status_.total = palm.bytesTotal();
            status_.received = palm.received();
            if (sending && palm.phase() == PalmBeam::Phase::Done) status_.accepted = 1;
            LightLock_Unlock(&lock_);
        }
        if (palm.finished()) {
            if (!finishedAt) finishedAt = now;
            if (now - finishedAt > 500) break;
        }
        sleepMs(2);
    }
    if (quit_ && !palm.finished()) {
        palm.cancel(nowMs());
        for (int i = 0; i < 50; i++) {   // a moment to send DISC
            Bytes f;
            while (palm.takeFrame(f)) { const Bytes w = sirWrap(f, palm.extraBofs()); ir.write(w.data(), w.size()); }
            size_t n;
            while ((n = ir.read(buf, sizeof buf)) > 0) deframer.feed(buf, n);
            while (deframer.take(f)) palm.onFrame(f, nowMs());
            palm.tick(nowMs());
            sleepMs(10);
        }
    }
}

} // namespace beam
