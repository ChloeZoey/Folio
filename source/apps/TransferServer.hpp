#pragma once
// A tiny HTTP/1.1 server for Wi-Fi transfer. It runs on the main thread:
// poll() is called once a frame from the Transfer screen, uses non-blocking
// sockets only and stops after a few milliseconds, so the UI never waits on
// the network. Because requests are handled right there, handlers may read
// and change the data stores directly (they aren't thread-safe).
//
// The network is only up between start() and stop(): socInit on start,
// socExit on stop. The server also stops itself when the console goes to
// the HOME menu, to sleep, or the app exits (an APT hook), and says so
// through stoppedByApt().
//
// Every response closes its connection (no keep-alive); requests are capped
// at kMaxRequest bytes and at most kMaxConnections are served at once.

#include <3ds.h>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "apps/TransferMath.hpp"

namespace transfer {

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

class Server {
public:
    enum class State {
        Off,         // not started, or stopped
        NoNetwork,   // started, but the console has no IP address (Wi-Fi off / not connected)
        Listening,
        Failed,      // couldn't start (see error())
    };

    Server();
    ~Server();
    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    void start();
    void stop();
    void poll(const Handler& handler);

    State state() const { return state_; }
    const std::string& ip() const { return ip_; }    // "192.168.1.20"
    int port() const { return port_; }
    std::string url() const;                          // "http://192.168.1.20/"
    const char* error() const { return error_; }
    int connections() const { return (int)conns_.size(); }
    bool busy() const;                                // a response is being sent
    // True once after the server was stopped by HOME, sleep or exit.
    bool takeStoppedByApt();

private:
    struct Conn {
        int fd = -1;
        std::string peer;
        std::string in;
        bool writing = false;
        bool closing = false;   // response sent, waiting for the browser to close
        std::string out;
        size_t outPos = 0;
        std::unique_ptr<Body> stream;
        u64 lastActive = 0;
    };

    static void aptHookFn(APT_HookType hook, void* param);
    bool openListener();
    void closeListener();
    void closeConn(Conn& c);
    void respond(Conn& c, Response& res);
    void readConn(Conn& c, const Handler& handler);
    bool writeConn(Conn& c, u64 deadline);   // false when the response is all sent (or failed)
    void drainConn(Conn& c);

    State state_ = State::Off;
    u32* socBuf_ = nullptr;
    int listenFd_ = -1;
    std::string ip_;
    int port_ = 0;
    const char* error_ = "";
    u64 nextCheck_ = 0;
    std::vector<std::unique_ptr<Conn>> conns_;
    aptHookCookie hook_;
    volatile bool stoppedByApt_ = false;
};

} // namespace transfer
