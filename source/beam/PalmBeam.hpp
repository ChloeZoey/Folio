#pragma once
// Beaming with a Palm (EXPERIMENTAL: written from the IrDA specs and Palm
// OS's own beaming code, not yet tried on a Palm). Pure; host-tested with a
// loopback of our sender against our receiver in tests/palm_test.cpp.
//
// Sending (we are the IrLAP primary):
//   discovery (XID, 6 slots) -> SNRM/UA at 9600 baud
//   IrLMP connect to LSAP 0 -> IAS GetValueByClass("OBEX", then
//     "OBEX:IrXfer", "IrDA:TinyTP:LsapSel") -> the Palm's OBEX LSAP
//   IrLMP connect to it with TinyTP credit -> OBEX CONNECT, PUT, DISCONNECT
//   IrLMP and IrLAP disconnect
// Receiving (we are the secondary): answer discovery, accept the
// connection, answer IAS queries (OBEX lives at kObexLsap), accept the
// IrLMP/TinyTP connection and run an OBEX server. Each object PUT is kept
// and handed over; the Palm hears "Success" as soon as it's stored, and the
// user decides afterwards (a Palm won't wait for a person). Then we listen
// again, until the user leaves the screen.

#include <cstdint>
#include <deque>
#include <memory>
#include <string>

#include "beam/Irlap.hpp"
#include "beam/Obex.hpp"
#include "beam/Tinytp.hpp"

namespace beam {

class PalmBeam {
public:
    enum class Mode { Send, Receive };
    enum class Phase { Looking, Connected, Transferring, Done, Failed, Cancelled };

    struct Config {
        Mode mode = Mode::Send;
        uint32_t address = 0x2A3D5F01;   // random per session
        uint8_t connAddr = 0x54;
        std::string nickname = "Folio 3DS";
        size_t maxObject = 64 * 1024;
        int maxObjects = 20;
        uint32_t stepTimeoutMs = 15000;
        irlap::Station::Config link;     // timings; role, address, name are set from above
    };
    static constexpr uint8_t kObexLsap = 0x05, kIasClientLsap = 0x10, kObexClientLsap = 0x11;

    explicit PalmBeam(const Config& c);

    void setObject(const obex::Object& o) { object_ = o; }   // Send mode, before start
    void start(uint64_t now);
    void onFrame(const Bytes& irlapFrame, uint64_t now);
    void tick(uint64_t now);
    bool takeFrame(Bytes& out);                // IrLAP frames to wrap in SIR and send
    bool takeObject(obex::Object& out);        // Receive mode: objects the Palm sent
    void cancel(uint64_t now);

    Phase phase() const { return phase_; }
    bool finished() const { return phase_ == Phase::Done || phase_ == Phase::Failed || phase_ == Phase::Cancelled; }
    const std::string& error() const { return error_; }
    std::string peerName() const { return link_ ? link_->peerName() : std::string(); }
    size_t bytesDone() const;
    size_t bytesTotal() const;
    int received() const { return received_; }
    int extraBofs() const { return link_ ? link_->peerExtraBofs() : 0; }
    int minTurnaroundUs() const { return link_ ? link_->peerMinTurnaroundUs() : 10000; }
    uint8_t refusal() const { return client_ ? client_->refusal() : 0; }

private:
    enum class Step { Link, IasConnect, IasQuery, ObexConnect, Obex, Closing };
    void newLink(uint64_t now);
    void pump(uint64_t now);
    void onPdu(const Bytes& sdu, uint64_t now);
    void fail(const std::string& why);
    void advance(Step s, uint64_t now) { step_ = s; stepAt_ = now; }

    Config cfg_;
    Phase phase_ = Phase::Looking;
    Step step_ = Step::Link;
    uint64_t stepAt_ = 0;
    std::string error_;
    std::unique_ptr<irlap::Station> link_;
    std::deque<Bytes> frames_;
    obex::Object object_;
    std::unique_ptr<obex::Client> client_;
    std::unique_ptr<obex::Server> server_;
    std::unique_ptr<Tinytp> ttp_;
    obex::Reader reader_{0xFFFF};
    Bytes stream_;
    uint8_t peerObexLsap_ = 0, ourObexLsap_ = 0;
    int iasTry_ = 0;
    std::deque<obex::Object> objects_;
    int received_ = 0;
};

} // namespace beam
