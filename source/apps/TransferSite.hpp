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
// (encrypted files stay encrypted), and voice memos, streamed as WAV files
// (decrypted, and decoded when compressed, a block at a time) or as their
// compressed .opus files (decrypted a block at a time).
//
// Imports: a .vcf/.ics file (POST /import, up to web::kMaxUpload) is read
// (TransferImport), shown, and kept here until the same browser posts which
// entries to add (POST /import/add); nothing is added before that.

#include <3ds/types.h>
#include <string>
#include <vector>

#include "apps/TransferImport.hpp"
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
    // Whether a request bigger than transfer::kMaxRequest may send its body
    // (seen with its head only): an import upload, addressed to this
    // console, from a signed-in browser, posted from these pages.
    bool admitUpload(const web::Request& head, const std::string& host, int port) const;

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
    void importFile(const web::Request& req, transfer::Response& res);
    void importAdd(const web::Request& req, transfer::Response& res);

    std::string code_;
    std::vector<std::string> tokens_;   // newest last
    web::PairThrottle throttle_;
    std::vector<LogLine> log_;
    std::string lastPeer_;
    u64 lastPeerMs_ = 0;

    // An import read and shown, waiting for the browser that sent it to
    // say what to add (one at a time; a new one replaces it).
    std::vector<importer::Entry> pending_;
    std::string pendingId_, pendingSession_;
};
