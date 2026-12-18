#include "beam/PalmBeam.hpp"

#include "beam/Ias.hpp"
#include "beam/Irlmp.hpp"

namespace beam {

namespace {
const char* const kIasClasses[] = {"OBEX", "OBEX:IrXfer"};
constexpr const char* kLsapAttr = "IrDA:TinyTP:LsapSel";
} // namespace

PalmBeam::PalmBeam(const Config& c) : cfg_(c) {}

void PalmBeam::newLink(uint64_t now)
{
    irlap::Station::Config lc = cfg_.link;
    lc.role = cfg_.mode == Mode::Send ? irlap::Station::Role::Primary : irlap::Station::Role::Secondary;
    lc.address = cfg_.address;
    lc.connAddr = cfg_.connAddr;
    lc.nickname = cfg_.nickname;
    link_ = std::make_unique<irlap::Station>(lc);
    ttp_.reset();
    server_.reset();
    stream_.clear();
    reader_ = obex::Reader(0xFFFF);
    peerObexLsap_ = ourObexLsap_ = 0;
    iasTry_ = 0;
    advance(Step::Link, now);
    link_->start(now);
}

void PalmBeam::start(uint64_t now)
{
    phase_ = Phase::Looking;
    newLink(now);
}

bool PalmBeam::takeFrame(Bytes& out)
{
    if (link_) {
        Bytes f;
        while (link_->takeFrame(f)) frames_.push_back(std::move(f));
    }
    if (frames_.empty()) return false;
    out = std::move(frames_.front());
    frames_.pop_front();
    return true;
}

bool PalmBeam::takeObject(obex::Object& out)
{
    if (objects_.empty()) return false;
    out = std::move(objects_.front());
    objects_.pop_front();
    return true;
}

void PalmBeam::fail(const std::string& why)
{
    if (finished()) return;
    phase_ = Phase::Failed;
    error_ = why;
}

void PalmBeam::cancel(uint64_t now)
{
    if (finished()) return;
    if (link_ && link_->state() == irlap::Station::State::Connected) link_->disconnect(now);
    phase_ = Phase::Cancelled;
    error_ = "Cancelled";
}

size_t PalmBeam::bytesDone() const
{
    if (client_) return client_->sent();
    if (server_) return server_->receivedBytes();
    return 0;
}

size_t PalmBeam::bytesTotal() const
{
    if (cfg_.mode == Mode::Send) return object_.body.size();
    return server_ ? server_->expectedBytes() : 0;
}

void PalmBeam::onFrame(const Bytes& f, uint64_t now)
{
    if (!link_) return;
    if (phase_ == Phase::Cancelled) {   // still let the link close politely
        link_->onFrame(f, now);
        return;
    }
    if (finished()) return;
    link_->onFrame(f, now);
    pump(now);
}

void PalmBeam::tick(uint64_t now)
{
    if (!link_) return;
    link_->tick(now);
    if (finished()) return;
    pump(now);
    if (finished()) return;
    if (cfg_.mode == Mode::Send && step_ != Step::Link && step_ != Step::Obex && now - stepAt_ > cfg_.stepTimeoutMs)
        fail(step_ == Step::IasQuery || step_ == Step::IasConnect ? "The Palm didn't say where to beam" : "The Palm stopped answering");
}

void PalmBeam::onPdu(const Bytes& sdu, uint64_t now)
{
    irlmp::Pdu p;
    if (!irlmp::decode(sdu, p)) return;
    auto send = [&](const irlmp::Pdu& out) { link_->send(irlmp::encode(out)); };

    if (cfg_.mode == Mode::Receive) {
        if (p.control && p.op == irlmp::Connect) {
            if (p.dlsap == irlmp::kIasLsap) {
                send(irlmp::confirm(p.slsap, irlmp::kIasLsap));
            } else if (p.dlsap == kObexLsap) {
                ttp_ = std::make_unique<Tinytp>();
                ttp_->onConnect(p.data);
                server_ = std::make_unique<obex::Server>(cfg_.maxObject);
                stream_.clear();
                reader_ = obex::Reader(0xFFFF);
                peerObexLsap_ = p.slsap;
                ourObexLsap_ = kObexLsap;
                send(irlmp::confirm(p.slsap, kObexLsap, ttp_->connectData()));
                phase_ = Phase::Transferring;
            } else {
                send(irlmp::disconnect(p.slsap, p.dlsap, irlmp::NoSuchLsap));
            }
            return;
        }
        if (!p.control && p.dlsap == irlmp::kIasLsap) {
            std::string cls, attr;
            if (ias::parseQuery(p.data, cls, attr))
                send(irlmp::data(p.slsap, irlmp::kIasLsap, ias::response(ias::lookup(cls, attr, kObexLsap, cfg_.nickname))));
            return;
        }
        if (!p.control && p.dlsap == kObexLsap && ttp_ && server_) {
            ttp_->onPdu(p.data, stream_);
            reader_.feed(stream_);
            stream_.clear();
            Bytes packet;
            bool bad = false;
            while (reader_.next(packet, bad)) {
                server_->onPacket(packet);
                Bytes reply;
                while (server_->takePacket(reply)) ttp_->write(reply);
                obex::Object o;
                while (server_->takeObject(o)) {
                    if (received_ < cfg_.maxObjects) { objects_.push_back(std::move(o)); received_++; }
                }
            }
            return;
        }
        return;
    }

    // Sending.
    switch (step_) {
    case Step::IasConnect:
        if (p.control && p.op == irlmp::ConnectConfirm && p.dlsap == kIasClientLsap) {
            send(irlmp::data(irlmp::kIasLsap, kIasClientLsap, ias::query(kIasClasses[iasTry_], kLsapAttr)));
            advance(Step::IasQuery, now);
        } else if (p.control && p.op == irlmp::Disconnect) {
            fail("The Palm has no beam service");
        }
        return;
    case Step::IasQuery: {
        if (p.control || p.dlsap != kIasClientLsap) return;
        ias::Answer a;
        if (!ias::parseResponse(p.data, a)) return;
        if (a.rc != ias::Success || a.type != 1 || a.integer == 0 || a.integer > 0x6F) {
            if (++iasTry_ < (int)(sizeof kIasClasses / sizeof *kIasClasses)) {
                send(irlmp::data(irlmp::kIasLsap, kIasClientLsap, ias::query(kIasClasses[iasTry_], kLsapAttr)));
                stepAt_ = now;
            } else {
                fail("The Palm doesn't accept beamed items (is Beam Receive on?)");
            }
            return;
        }
        peerObexLsap_ = (uint8_t)a.integer;
        ourObexLsap_ = kObexClientLsap;
        send(irlmp::disconnect(irlmp::kIasLsap, kIasClientLsap));
        ttp_ = std::make_unique<Tinytp>();
        send(irlmp::connect(peerObexLsap_, ourObexLsap_, ttp_->connectData()));
        advance(Step::ObexConnect, now);
        return;
    }
    case Step::ObexConnect:
        if (p.control && p.op == irlmp::ConnectConfirm && p.dlsap == ourObexLsap_) {
            ttp_->onConnect(p.data);
            client_ = std::make_unique<obex::Client>(object_);
            client_->start();
            phase_ = Phase::Transferring;
            advance(Step::Obex, now);
        } else if (p.control && p.op == irlmp::Disconnect) {
            fail("The Palm refused the beam");
        }
        return;
    case Step::Obex:
        if (p.control && p.op == irlmp::Disconnect) {
            if (client_->state() != obex::Client::State::Done) fail("The Palm hung up");
            return;
        }
        if (p.control || p.dlsap != ourObexLsap_) return;
        ttp_->onPdu(p.data, stream_);
        reader_.feed(stream_);
        stream_.clear();
        {
            Bytes packet;
            bool bad = false;
            while (reader_.next(packet, bad)) client_->onPacket(packet);
            if (bad) fail("The Palm sent something odd");
        }
        return;
    default: return;
    }
}

void PalmBeam::pump(uint64_t now)
{
    using S = irlap::Station::State;
    const S ls = link_->state();

    if (cfg_.mode == Mode::Receive) {
        if (ls == S::Closed || ls == S::Failed) {   // one Palm done (or gone): listen again
            newLink(now);
            phase_ = Phase::Looking;
            return;
        }
        if (ls == S::Connected && phase_ == Phase::Looking) phase_ = Phase::Connected;
    } else {
        if (ls == S::Failed) { fail(link_->error()); return; }
        if (ls == S::Closed) {
            if (client_ && (client_->state() == obex::Client::State::Done)) phase_ = Phase::Done;
            else if (client_ && client_->refusal()) fail("The Palm said no");
            else fail("The Palm closed the link");
            return;
        }
        if (ls == S::Connected && step_ == Step::Link) {
            phase_ = Phase::Connected;
            link_->send(irlmp::encode(irlmp::connect(irlmp::kIasLsap, kIasClientLsap)));
            advance(Step::IasConnect, now);
        }
    }

    Bytes sdu;
    while (link_->receive(sdu)) {
        onPdu(sdu, now);
        if (finished()) return;
    }

    if (client_) {
        Bytes packet;
        while (client_->takePacket(packet)) ttp_->write(packet);
        const auto st = client_->state();
        if ((st == obex::Client::State::Done || st == obex::Client::State::Failed) && step_ == Step::Obex && ttp_->idle()) {
            if (st == obex::Client::State::Failed && !client_->refusal()) { fail("The Palm didn't take it"); return; }
            link_->send(irlmp::encode(irlmp::disconnect(peerObexLsap_, ourObexLsap_)));
            link_->disconnect(now);
            advance(Step::Closing, now);
        }
    }
    // TinyTP out: keep at most a couple of PDUs queued in IrLAP.
    if (ttp_ && link_->txIdle()) {
        Bytes pdu;
        const size_t room = link_->maxInfo() > 3 ? link_->maxInfo() - 3 : 1;
        if (ttp_->nextPdu(pdu, room)) link_->send(irlmp::encode(irlmp::data(peerObexLsap_, ourObexLsap_, pdu)));
    }
}

} // namespace beam
