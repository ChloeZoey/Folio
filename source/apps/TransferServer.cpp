#include "apps/TransferServer.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <malloc.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

namespace transfer {

namespace {
constexpr size_t kSocBufSize = 0x100000;
constexpr u64 kIdleMs = 20000;          // a silent connection is dropped after this
constexpr u64 kLingerMs = 2000;        // after a response, for the browser to close its end
constexpr u64 kFrameBudgetMs = 6;       // network work per frame
constexpr size_t kChunk = 16 * 1024;    // streamed bodies are read this much at a time
const int kPorts[] = {80, 8080};        // 80 makes the address shortest; 8080 if it's taken

bool wouldBlock() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS; }

void setNonBlocking(int fd) { fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK); }

// The console's address, or 0 when it isn't on a network.
u32 hostAddress()
{
    const u32 a = (u32)gethostid();
    if (a == 0 || a == 0xFFFFFFFFu || a == htonl(INADDR_LOOPBACK)) return 0;
    return a;
}
} // namespace

Server::Server() { aptHook(&hook_, aptHookFn, this); }

Server::~Server()
{
    stop();
    aptUnhook(&hook_);
}

void Server::aptHookFn(APT_HookType hook, void* param)
{
    Server* s = (Server*)param;
    if (hook == APTHOOK_ONSUSPEND || hook == APTHOOK_ONSLEEP || hook == APTHOOK_ONEXIT) {
        if (s->state_ != State::Off) {
            s->stop();
            s->stoppedByApt_ = true;
        }
    }
}

bool Server::takeStoppedByApt()
{
    const bool was = stoppedByApt_;
    stoppedByApt_ = false;
    return was;
}

void Server::start()
{
    if (state_ != State::Off) return;
    error_ = "";
    socBuf_ = (u32*)memalign(0x1000, kSocBufSize);
    if (!socBuf_) {
        state_ = State::Failed;
        error_ = "Not enough memory for the network.";
        return;
    }
    if (R_FAILED(socInit(socBuf_, kSocBufSize))) {
        free(socBuf_);
        socBuf_ = nullptr;
        state_ = State::Failed;
        error_ = "The network service didn't start.";
        return;
    }
    state_ = State::NoNetwork;
    nextCheck_ = 0;   // look for an address straight away
}

void Server::stop()
{
    if (state_ == State::Off) return;
    for (auto& c : conns_) closeConn(*c);
    conns_.clear();
    closeListener();
    if (socBuf_) {
        socExit();
        free(socBuf_);
        socBuf_ = nullptr;
    }
    ip_.clear();
    state_ = State::Off;
}

std::string Server::url() const
{
    if (ip_.empty()) return "";
    return "http://" + ip_ + (port_ == 80 ? std::string("/") : ":" + std::to_string(port_) + "/");
}

bool Server::busy() const
{
    for (const auto& c : conns_)
        if (c->writing && !c->closing) return true;
    return false;
}

bool Server::openListener()
{
    for (int port : kPorts) {
        const int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
        if (fd < 0) break;
        const int yes = 1;
        setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
        sockaddr_in addr;
        memset(&addr, 0, sizeof addr);
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        if (bind(fd, (sockaddr*)&addr, sizeof addr) == 0 && listen(fd, kMaxConnections) == 0) {
            setNonBlocking(fd);
            listenFd_ = fd;
            port_ = port;
            return true;
        }
        close(fd);
    }
    return false;
}

void Server::closeListener()
{
    if (listenFd_ >= 0) close(listenFd_);
    listenFd_ = -1;
}

void Server::closeConn(Conn& c)
{
    if (c.fd >= 0) close(c.fd);
    c.fd = -1;
    c.stream.reset();
}

void Server::respond(Conn& c, Response& res)
{
    const bool streamed = res.stream != nullptr;
    char line[96];
    snprintf(line, sizeof line, "HTTP/1.1 %d %s\r\n", res.status, web::statusText(res.status));
    std::string head = line;
    head += "Content-Type: " + res.contentType + "\r\n";
    if (!streamed) head += "Content-Length: " + std::to_string(res.body.size()) + "\r\n";
    else if (res.streamLength >= 0) head += "Content-Length: " + std::to_string(res.streamLength) + "\r\n";
    head += "Connection: close\r\n"
            "Cache-Control: no-store\r\n"
            "X-Content-Type-Options: nosniff\r\n"
            "X-Frame-Options: DENY\r\n"
            "Referrer-Policy: same-origin\r\n"
            "Content-Security-Policy: default-src 'none'; style-src 'unsafe-inline'; form-action 'self'; "
            "frame-ancestors 'none'\r\n";
    for (const auto& h : res.headers) head += h.first + ": " + h.second + "\r\n";
    head += "\r\n";
    c.in.clear();
    c.in.shrink_to_fit();
    c.writing = true;
    c.out = std::move(head);
    if (!streamed) c.out += res.body;
    c.outPos = 0;
    c.stream = std::move(res.stream);
}

void Server::readConn(Conn& c, const Handler& handler)
{
    char buf[4096];
    for (;;) {
        const ssize_t n = recv(c.fd, buf, sizeof buf, 0);
        if (n > 0) {
            c.in.append(buf, (size_t)n);
            c.lastActive = osGetTime();
            if (c.in.size() > kMaxRequest) break;
            continue;
        }
        if (n == 0 || !wouldBlock()) {   // closed by the browser, or an error
            closeConn(c);
            return;
        }
        break;
    }
    web::Request req;
    Response res;
    switch (web::parseRequest(c.in, kMaxRequest, req)) {
    case web::Parse::Incomplete: return;
    case web::Parse::Done: handler(req, c.peer, res); break;
    case web::Parse::TooLarge:
        res.status = 413;
        res.contentType = "text/plain; charset=utf-8";
        res.body = "Too large: Folio accepts up to 64 KB at a time.\n";
        break;
    case web::Parse::Bad:
        res.status = 400;
        res.contentType = "text/plain; charset=utf-8";
        res.body = "Bad request.\n";
        break;
    }
    respond(c, res);
}

void Server::drainConn(Conn& c)
{
    char buf[1024];
    for (;;) {
        const ssize_t n = recv(c.fd, buf, sizeof buf, 0);
        if (n > 0) continue;
        if (n == 0 || !wouldBlock()) closeConn(c);
        return;
    }
}

bool Server::writeConn(Conn& c, u64 deadline)
{
    static char chunk[kChunk];
    // At least one pass every frame, however long the rest of the frame took.
    for (bool first = true; first || osGetTime() < deadline; first = false) {
        if (c.outPos >= c.out.size()) {
            if (!c.stream) return false;   // all sent
            const long n = c.stream->read(chunk, sizeof chunk);
            if (n <= 0) return false;      // end (or a read error: the browser sees a short download)
            c.out.assign(chunk, (size_t)n);
            c.outPos = 0;
        }
        const ssize_t n = send(c.fd, c.out.data() + c.outPos, c.out.size() - c.outPos, 0);
        if (n > 0) {
            c.outPos += (size_t)n;
            c.lastActive = osGetTime();
            continue;
        }
        if (n < 0 && wouldBlock()) return true;   // the socket's buffer is full: next frame
        return false;
    }
    return true;
}

void Server::poll(const Handler& handler)
{
    if (state_ == State::Off || state_ == State::Failed) return;
    const u64 now = osGetTime();

    // Find (or lose) the network about every two seconds.
    if (now >= nextCheck_) {
        nextCheck_ = now + 2000;
        const u32 addr = hostAddress();
        char ip[20] = "";
        if (addr) {
            in_addr a;
            a.s_addr = addr;
            snprintf(ip, sizeof ip, "%s", inet_ntoa(a));
        }
        if (!addr || (listenFd_ >= 0 && ip_ != ip)) {   // gone, or a new address
            for (auto& c : conns_) closeConn(*c);
            conns_.clear();
            closeListener();
            ip_.clear();
            state_ = State::NoNetwork;
        }
        if (addr && listenFd_ < 0) {
            if (!openListener()) {
                state_ = State::Failed;
                error_ = "Couldn't open a port for the browser.";
                return;
            }
            ip_ = ip;
            state_ = State::Listening;
        }
    }
    if (state_ != State::Listening) return;

    // New connections. Past the limit they're turned away at once.
    for (int k = 0; k < kMaxConnections; k++) {
        sockaddr_in from;
        socklen_t len = sizeof from;
        const int fd = accept(listenFd_, (sockaddr*)&from, &len);
        if (fd < 0) break;
        if ((int)conns_.size() >= kMaxConnections) {
            close(fd);
            continue;
        }
        setNonBlocking(fd);
        auto c = std::make_unique<Conn>();
        c->fd = fd;
        c->peer = inet_ntoa(from.sin_addr);
        c->lastActive = now;
        conns_.push_back(std::move(c));
    }

    const u64 deadline = osGetTime() + kFrameBudgetMs;
    for (auto& cp : conns_) {
        Conn& c = *cp;
        if (c.fd < 0) continue;
        if (!c.writing) readConn(c, handler);
        if (c.fd >= 0 && c.writing && !c.closing && !writeConn(c, deadline)) {
            // Sent: say so, then wait briefly for the browser to hang up, so
            // closing can't throw away the end of the response.
            shutdown(c.fd, SHUT_WR);
            c.closing = true;
            c.lastActive = osGetTime();
        }
        if (c.fd >= 0 && c.closing) drainConn(c);
        if (c.fd >= 0 && osGetTime() - c.lastActive > (c.closing ? kLingerMs : kIdleMs)) closeConn(c);
    }
    for (size_t i = 0; i < conns_.size();) {
        if (conns_[i]->fd < 0) conns_.erase(conns_.begin() + i);
        else i++;
    }
}

} // namespace transfer
