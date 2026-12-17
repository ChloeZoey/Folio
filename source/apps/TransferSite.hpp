#pragma once
// The web pages Wi-Fi transfer serves, and who may see them.
//
// A browser first types the pairing code shown on the 3DS; it then gets a
// session cookie (a random token) that every other page requires. The code
// and all sessions are replaced each time the Transfer screen starts sharing.
// Wrong codes are throttled (web::PairThrottle).
//
// Pages read the data stores directly and changes (a new note, items added
// to a list) go through the stores too: handle() runs on the main thread
// (see TransferServer.hpp). Nothing is served from disk as-is except the
// backup download, which is a tar of exactly the files Backup copies
// (encrypted files stay encrypted).

#include <3ds/types.h>
#include <string>
#include <vector>

#include "apps/TransferMath.hpp"
#include "apps/TransferServer.hpp"

class TransferSite {
public:
    // New pairing code; every session and the log are forgotten.
    void reset();
    const std::string& code() const { return code_; }
    void setCode(const std::string& code) { code_ = code; }   // debug builds only (fixed code for testing)

    // `host` and `port` are the server's own address: requests naming any
    // other host are refused (a guard against DNS rebinding).
    void handle(const web::Request& req, const std::string& peer, transfer::Response& res, const std::string& host,
                int port);

    // For the 3DS screen.
    struct LogLine {
        std::string text;
        u64 ms;
    };
    const std::vector<LogLine>& log() const { return log_; }   // newest last
    // The browser that made the last signed-in request in the last minute ("" if none).
    std::string activePeer(u64 nowMs) const;
    int sessions() const { return (int)tokens_.size(); }
    int throttleSeconds(u64 nowMs) const { return throttle_.secondsLeft(nowMs); }

private:
    bool signedIn(const web::Request& req) const;
    void note(const std::string& text);

    std::string code_;
    std::vector<std::string> tokens_;   // newest last
    web::PairThrottle throttle_;
    std::vector<LogLine> log_;
    std::string lastPeer_;
    u64 lastPeerMs_ = 0;
};
