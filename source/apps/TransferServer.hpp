#pragma once
// A tiny HTTPS/1.1 server for Wi-Fi transfer.
//
// Two threads share the work:
//  - A network worker (lower priority than the UI, same core, so it only
//    runs while the UI waits for the next frame) owns every socket and all
//    TLS: it accepts, runs the handshakes (their key-exchange and signature
//    math takes a good part of a second on an Old 3DS, which would freeze
//    the screen on the main thread), decrypts what browsers send and
//    encrypts what goes back. It also answers the plain-HTTP port, with
//    only a redirect to the https:// address.
//  - The main thread: poll() is called once a frame from the Transfer
//    screen. It takes the decrypted bytes of each connection, and once a
//    whole request is there, calls the handler and hands the response back.
//    Handlers run on the main thread, so they may read and change the data
//    stores directly (they aren't thread-safe). Large bodies are produced a
//    piece at a time, a few milliseconds a frame.
// The two only meet in each connection's plaintext buffers, under a lock.
//
// The network is only up between start() and stop(): socInit on start,
// socExit on stop. The server also stops itself when the console goes to
// the HOME menu, to sleep, or the app exits (an APT hook), and says so
// through stoppedByApt().
//
// HTTPS needs the console's certificate (transfer::Identity) for its current
// address: when it isn't ready, the state is NeedsIdentity and the screen
// makes it (behind a "please wait" popup), then calls identityReady().
//
// Every response closes its connection (no keep-alive; TLS session tickets
// make the next handshake cheap); requests are capped at kMaxRequest bytes
// (an admitted upload: web::kMaxUpload, see Admit) and at most
// kMaxConnections are served at once.

#include <3ds.h>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "apps/TransferMath.hpp"

namespace transfer {

class Identity;
class TlsConfig;

constexpr size_t kMaxRequest = 64 * 1024;
constexpr int kMaxConnections = 4;

// A response body produced a piece at a time (large downloads).
class Body {
public:
    virtual ~Body() = default;
    // Fills up to `max` bytes; returns how many (0 at the end, < 0 on error).
    virtual long read(char* buf, size_t max) = 0;
};

struct Response {
    int status = 200;
    std::string contentType = "text/html; charset=utf-8";
    std::vector<std::pair<std::string, std::string>> headers;   // extra ones
    std::string body;
    std::unique_ptr<Body> stream;   // if set, sent instead of `body`...
    long long streamLength = -1;    // ...with this Content-Length (-1: unknown)
};

using Handler = std::function<void(const web::Request& req, const std::string& peer, Response& res)>;
// Asked (with the head only: no body yet) whether a request bigger than
// kMaxRequest may send its body (up to web::kMaxUpload); only for what
// web::admitsUpload allows, and one such request at a time. Unanswered or
// false: 413.
using Admit = std::function<bool(const web::Request& head)>;

class Server {
public:
    enum class State {
        Off,            // not started, or stopped
        NoNetwork,      // started, but the console has no IP address (Wi-Fi off / not connected)
        NeedsIdentity,  // on the network; the certificate for pendingIp() isn't ready yet
        Listening,
        Failed,         // couldn't start (see error())
    };

    Server();
    ~Server();
    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    // The certificate to serve with; must outlive the server.
    void setIdentity(Identity* identity) { identity_ = identity; }
    void start();
    void stop();
    void poll(const Handler& handler, const Admit& admit = nullptr);
    // After NeedsIdentity: the identity was prepared for pendingIp() (or it
    // failed, which stops the server with `error`).
    void identityReady(bool ok, const char* error);

    State state() const { return state_; }
    const std::string& ip() const { return ip_; }    // "192.168.1.20"
    const std::string& pendingIp() const { return pendingIp_; }
    int port() const { return port_; }                // the HTTPS port (443, or 8443)
    int httpPort() const { return httpPort_; }        // the redirecting one (80, 8080; 0 if none)
    std::string url() const;                          // "https://192.168.1.20/"
    const char* error() const { return error_; }
    int connections() const;
    bool busy() const;                                // a response is being sent
    // True once after the server was stopped by HOME, sleep or exit.
    bool takeStoppedByApt();

    // Handshakes done, how many resumed a session, and the last full one's
    // time (ms, from the first byte to the end).
    struct Stats {
        int full = 0, resumed = 0, failed = 0;
        int lastFullMs = 0, lastResumedMs = 0, maxFullMs = 0;
        int lastError = 0, lastErrorPhase = 0;   // mbedtls error that closed a connection, and when
    };
    Stats stats() const;

private:
    struct Conn;
    struct Plain;

    static void aptHookFn(APT_HookType hook, void* param);
    static void workerMain(void* self);
    bool startWorker(const std::string& ip);
    void stopWorker();
    void serve(const Handler& handler, const Admit& admit);

    // Worker side.
    void workerLoop();
    bool acceptTls(u64 now);
    bool acceptPlain(u64 now);
    bool stepTls(Conn& c, u64 now, bool& progress);
    bool stepPlain(Plain& p, u64 now, bool& progress);
    void finishTls(Conn* c);
    bool fail(Conn& c, int error);

    State state_ = State::Off;
    u32* socBuf_ = nullptr;
    Identity* identity_ = nullptr;
    std::unique_ptr<TlsConfig> tls_;
    int listenFd_ = -1, httpFd_ = -1;
    std::string ip_, pendingIp_;
    int port_ = 0, httpPort_ = 0;
    const char* error_ = "";
    u64 nextCheck_ = 0;
    aptHookCookie hook_;
    volatile bool stoppedByApt_ = false;

    // Shared with the worker.
    mutable LightLock lock_;
    std::vector<Conn*> conns_;   // the worker adds, the main thread deletes (once closed)
    Stats stats_;
    Thread thread_ = nullptr;
    volatile bool quit_ = false;

    // Worker only.
    std::vector<Conn*> live_;
    std::vector<std::unique_ptr<Plain>> plain_;
};

} // namespace transfer
