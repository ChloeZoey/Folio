#include "apps/TransferServer.hpp"

#include <algorithm>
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

#include <mbedtls/net_sockets.h>
#include <mbedtls/ssl.h>
#include <mbedtls/ssl_internal.h>   // handshake->resume, to count resumed sessions

#include "apps/TransferTls.hpp"

namespace transfer {

namespace {
constexpr size_t kSocBufSize = 0x100000;
constexpr u64 kIdleMs = 20000;          // a silent connection is dropped after this
constexpr u64 kLingerMs = 2000;         // after a response, for the browser to close its end
constexpr u64 kFrameBudgetMs = 6;       // main thread: producing streamed bodies, per frame
constexpr size_t kChunk = 16 * 1024;    // streamed bodies are read this much at a time
constexpr size_t kMaxPending = 64 * 1024;   // plaintext waiting for the worker, per connection
constexpr size_t kRecord = 16 * 1024;   // largest TLS record's plaintext
constexpr int kMaxPlain = 4;
constexpr int kBacklog = 8;             // connections waiting to be accepted            // plain-HTTP connections (they only get a redirect)
const int kTlsPorts[] = {443, 8443};    // 443 makes the address shortest; 8443 if it's taken
const int kHttpPorts[] = {80, 8080};

bool wouldBlock() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS; }

// Whether more than `ms` have passed since `since` (which may be a little
// later than `now`: then it hasn't).
bool expired(u64 now, u64 since, u64 ms) { return now > since && now - since > ms; }

void setNonBlocking(int fd) { fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK); }

// The console's address, or 0 when it isn't on a network.
u32 hostAddress()
{
    const u32 a = (u32)gethostid();
    if (a == 0 || a == 0xFFFFFFFFu || a == htonl(INADDR_LOOPBACK)) return 0;
    return a;
}

// A non-blocking listening socket on the first of `ports` that can be had.
int listenOn(const int* ports, size_t count, int& port)
{
    for (size_t i = 0; i < count; i++) {
        const int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
        if (fd < 0) return -1;
        const int yes = 1;
        setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
        sockaddr_in addr;
        memset(&addr, 0, sizeof addr);
        addr.sin_family = AF_INET;
        addr.sin_port = htons(ports[i]);
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        if (bind(fd, (sockaddr*)&addr, sizeof addr) == 0 && listen(fd, kBacklog) == 0) {
            setNonBlocking(fd);
            port = ports[i];
            return fd;
        }
        close(fd);
    }
    return -1;
}

std::string responseHead(const Response& res)
{
    const bool streamed = res.stream != nullptr;
    char line[96];
    snprintf(line, sizeof line, "HTTP/1.1 %d %s\r\n", res.status, web::statusText(res.status));
    std::string head = line;
    head += "Content-Type: " + res.contentType + "\r\n";
    if (!streamed) head += "Content-Length: " + std::to_string(res.body.size()) + "\r\n";
    else if (res.streamLength >= 0) head += "Content-Length: " + std::to_string(res.streamLength) + "\r\n";
    // No HSTS: the certificate is self-signed for an IP address, and HSTS
    // would forbid clicking past the browser's warning.
    bool ownReferrer = false;   // a response may set a stricter policy (pairing: no-referrer)
    for (const auto& h : res.headers) ownReferrer |= h.first == "Referrer-Policy";
    head += "Connection: close\r\n"
            "Cache-Control: no-store\r\n"
            "X-Content-Type-Options: nosniff\r\n"
            "X-Frame-Options: DENY\r\n";
    if (!ownReferrer) head += "Referrer-Policy: same-origin\r\n";
    head += "Content-Security-Policy: default-src 'none'; style-src 'unsafe-inline'; form-action 'self'; "
            "frame-ancestors 'none'\r\n";
    for (const auto& h : res.headers) head += h.first + ": " + h.second + "\r\n";
    head += "\r\n";
    return head;
}

void plainError(Response& res, int status, const char* text)
{
    res.status = status;
    res.contentType = "text/plain; charset=utf-8";
    res.body = text;
}
} // namespace

// A browser's TLS connection. The worker owns the socket and the TLS state;
// the main thread reads `in` and fills `out`.
struct Server::Conn {
    std::string peer;            // set before it's shared

    // Shared: only under Server::lock_.
    std::string in;              // plaintext received (the request)
    std::string out;             // plaintext to send (the response)
    bool responded = false;      // main: a response has been started (`in` is no longer wanted)
    bool outDone = false;        // main: `out` is complete once it's empty
    bool sent = false;           // worker: all sent, or the connection failed
    bool closed = false;         // worker: done with it; the main thread deletes it
    size_t limit = kMaxRequest;  // main: bytes of request taken (raised for an admitted upload)

    // Main thread only.
    size_t parsedSize = 0;
    size_t want = 0;             // the whole request's size, once its head was read (0: not yet)
    bool upload = false;         // admitted past kMaxRequest
    std::unique_ptr<Body> stream;

    // Worker only.
    int fd = -1;
    mbedtls_ssl_context ssl;
    enum Phase { Handshake, Open, Notify, Linger } phase = Handshake;
    bool resumed = false;
    std::string wbuf;            // plaintext being encrypted and sent
    size_t wpos = 0;
    u64 lastActive = 0, started = 0;
};

// A plain-HTTP connection: it only gets a redirect to the HTTPS address.
struct Server::Plain {
    int fd = -1;
    std::string in, out;
    size_t pos = 0;
    bool lingering = false;
    u64 lastActive = 0;
};

namespace {
int bioSend(void* ctx, const unsigned char* buf, size_t len)
{
    const int fd = *(const int*)ctx;
    const ssize_t n = send(fd, buf, len, 0);
    if (n > 0) return (int)n;
    if (n == 0 || wouldBlock()) return MBEDTLS_ERR_SSL_WANT_WRITE;
    return MBEDTLS_ERR_NET_SEND_FAILED;
}

int bioRecv(void* ctx, unsigned char* buf, size_t len)
{
    const int fd = *(const int*)ctx;
    const ssize_t n = recv(fd, buf, len, 0);
    if (n >= 0) return (int)n;   // 0: the browser closed it
    if (wouldBlock()) return MBEDTLS_ERR_SSL_WANT_READ;
    return MBEDTLS_ERR_NET_RECV_FAILED;
}
} // namespace

Server::Server()
{
    LightLock_Init(&lock_);
    aptHook(&hook_, aptHookFn, this);
}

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
    stopWorker();
    if (socBuf_) {
        socExit();
        free(socBuf_);
        socBuf_ = nullptr;
    }
    ip_.clear();
    pendingIp_.clear();
    state_ = State::Off;
}

void Server::identityReady(bool ok, const char* error)
{
    if (state_ != State::NeedsIdentity) return;
    if (!ok) {
        stop();
        state_ = State::Failed;
        error_ = error;
        return;
    }
    nextCheck_ = 0;   // start listening on the next poll
}

std::string Server::url() const { return ip_.empty() ? "" : web::httpsUrl(ip_, port_); }

int Server::connections() const
{
    LightLock_Lock(&lock_);
    int n = 0;
    for (const Conn* c : conns_) n += !c->closed;
    LightLock_Unlock(&lock_);
    return n;
}

bool Server::busy() const
{
    LightLock_Lock(&lock_);
    bool b = false;
    for (const Conn* c : conns_) b |= c->responded && !c->sent;
    LightLock_Unlock(&lock_);
    return b;
}

Server::Stats Server::stats() const
{
    LightLock_Lock(&lock_);
    const Stats s = stats_;
    LightLock_Unlock(&lock_);
    return s;
}

// ------------------------------------------------------------ main thread
bool Server::startWorker(const std::string& ip)
{
    tls_ = std::make_unique<TlsConfig>();
    if (!identity_ || !tls_->setup(*identity_)) {
        tls_.reset();
        error_ = "HTTPS couldn't be set up.";
        return false;
    }
    listenFd_ = listenOn(kTlsPorts, sizeof kTlsPorts / sizeof *kTlsPorts, port_);
    if (listenFd_ < 0) {
        tls_.reset();
        error_ = "Couldn't open a port for the browser.";
        return false;
    }
    // The plain port is a convenience (typing just the address): fine without it.
    httpFd_ = listenOn(kHttpPorts, sizeof kHttpPorts / sizeof *kHttpPorts, httpPort_);
    if (httpFd_ < 0) httpPort_ = 0;
    ip_ = ip;
    quit_ = false;
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    // Below the UI, on its core (like the SD writer and App::runBusy): it
    // runs while the UI waits for the next frame, so even a handshake's
    // slow math never holds up drawing.
    // 128 KB: a voice memo download decodes Opus on this thread too.
    thread_ = threadCreate(workerMain, this, 128 * 1024, prio + 1, -2, false);
    if (!thread_) {
        stopWorker();
        error_ = "Couldn't start the network worker.";
        return false;
    }
    return true;
}

void Server::stopWorker()
{
    if (thread_) {
        quit_ = true;
        threadJoin(thread_, U64_MAX);
        threadFree(thread_);
        thread_ = nullptr;
    }
    // The worker has closed every connection; only the shells are left.
    for (Conn* c : conns_) delete c;
    conns_.clear();
    if (listenFd_ >= 0) close(listenFd_);
    if (httpFd_ >= 0) close(httpFd_);
    listenFd_ = httpFd_ = -1;
    tls_.reset();
    ip_.clear();
}

void Server::poll(const Handler& handler, const Admit& admit)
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
        if (!addr || (thread_ && ip_ != ip)) {   // gone, or a new address
            stopWorker();
            state_ = State::NoNetwork;
        }
        if (addr && !thread_) {
            if (!identity_ || !identity_->readyFor(ip)) {
                pendingIp_ = ip;
                state_ = State::NeedsIdentity;
                return;
            }
            if (!startWorker(ip)) {
                state_ = State::Failed;
                return;
            }
            state_ = State::Listening;
        }
    }
    if (state_ == State::Listening) serve(handler, admit);
}

void Server::serve(const Handler& handler, const Admit& admit)
{
    std::vector<Conn*> list;
    LightLock_Lock(&lock_);
    for (size_t i = 0; i < conns_.size();) {
        if (conns_[i]->closed) {
            delete conns_[i];
            conns_.erase(conns_.begin() + i);
        } else {
            i++;
        }
    }
    list = conns_;   // the worker only adds: these stay valid until the next poll
    LightLock_Unlock(&lock_);

    static char chunk[kChunk];
    const u64 deadline = osGetTime() + kFrameBudgetMs;
    for (Conn* c : list) {
        if (!c->stream) {
            // A request, once it's all there. Until its head has been read
            // the bytes so far are looked at (a copy: they're small); after
            // that, only once the whole request is in, and then taken.
            std::string in;
            LightLock_Lock(&lock_);
            const size_t have = c->in.size();
            if (!c->responded && have != c->parsedSize && (!c->want || have >= c->want)) {
                if (c->want) in.swap(c->in);
                else in = c->in;
            }
            LightLock_Unlock(&lock_);
            if (in.empty()) continue;
            c->parsedSize = in.size();
            web::Request req;
            Response res;
            size_t bodyStart = 0, bodyLength = 0;
            web::Parse parsed = web::parseHead(in, kMaxRequest, req, bodyStart, bodyLength);
            bool noMemory = false;
            if (parsed == web::Parse::Done) {
                const size_t total = bodyStart + bodyLength;
                if (total > kMaxRequest && !c->upload) {
                    // Bigger than any page takes: only an upload the site agrees to.
                    int admitted = 0;   // uploads still coming in (`responded` is the main thread's own)
                    for (Conn* o : list) admitted += o->upload && o != c && !o->responded;
                    if (admitted == 0 && web::admitsUpload(req, bodyLength) && admit && admit(req)) {
                        // Room for the request and its body (a copy) and some to
                        // read it with: else say so now, not halfway through.
                        void* probe = malloc(total * 2 + 1024 * 1024);
                        noMemory = !probe;
                        free(probe);
                        if (!noMemory) {
                            c->upload = true;
                            LightLock_Lock(&lock_);
                            c->limit = total;
                            c->in.reserve(total);   // one allocation, not a doubling string
                            LightLock_Unlock(&lock_);
                        }
                    }
                }
                const size_t cap = c->upload ? total : kMaxRequest;
                if (total > cap) parsed = web::Parse::TooLarge;
                else if (in.size() < total) {
                    c->want = total;   // (`in` was a copy: it's taken only once whole)
                    continue;
                } else {
                    req.body.assign(in, bodyStart, bodyLength);
                    std::string().swap(in);   // the body is all that's kept
                }
            }
            if (noMemory) plainError(res, 503, "Not enough free memory on the 3DS for a file this big. Try a smaller one.\n");
            else switch (parsed) {
            case web::Parse::Incomplete: continue;
            case web::Parse::Done: handler(req, c->peer, res); break;
            case web::Parse::TooLarge: plainError(res, 413, "Too large: Folio accepts up to 64 KB at a time (4 MB for an import).\n"); break;
            case web::Parse::Bad: plainError(res, 400, "Bad request.\n"); break;
            }
            std::string out = responseHead(res);
            if (!res.stream) out += res.body;
            std::string().swap(res.body);
            c->stream = std::move(res.stream);
            LightLock_Lock(&lock_);
            std::string().swap(c->in);
            c->out = std::move(out);
            c->responded = true;
            c->outDone = !c->stream;
            LightLock_Unlock(&lock_);
            continue;   // its body starts next frame
        }
        // A streamed body: keep up to kMaxPending ready for the worker.
        for (bool first = true; first || osGetTime() < deadline; first = false) {
            LightLock_Lock(&lock_);
            const size_t pending = c->out.size();
            const bool gone = c->sent;
            LightLock_Unlock(&lock_);
            if (gone) {
                c->stream.reset();
                break;
            }
            if (pending >= kMaxPending) break;
            const long n = c->stream->read(chunk, sizeof chunk);
            LightLock_Lock(&lock_);
            if (n > 0) c->out.append(chunk, (size_t)n);
            else c->outDone = true;   // the end (or a read error: the browser sees a short download)
            LightLock_Unlock(&lock_);
            if (n <= 0) {
                c->stream.reset();
                break;
            }
        }
    }
}

// ----------------------------------------------------------------- worker
void Server::workerMain(void* self) { ((Server*)self)->workerLoop(); }

void Server::workerLoop()
{
    u64 lastProgress = osGetTime();
    while (!quit_) {
        const u64 now = osGetTime();
        bool progress = acceptTls(now);
        progress |= acceptPlain(now);
        for (size_t i = 0; i < live_.size();) {
            if (stepTls(*live_[i], now, progress)) {
                i++;
            } else {
                finishTls(live_[i]);
                live_.erase(live_.begin() + i);
            }
        }
        for (size_t i = 0; i < plain_.size();) {
            if (stepPlain(*plain_[i], now, progress)) {
                i++;
            } else {
                close(plain_[i]->fd);
                plain_.erase(plain_.begin() + i);
            }
        }
        if (progress) lastProgress = now;
        // Nothing happened: wait a little (less when a browser is active).
        else svcSleepThread(now - lastProgress < 1000 ? 2000000LL : 10000000LL);
    }
    for (Conn* c : live_) finishTls(c);
    live_.clear();
    for (auto& p : plain_) close(p->fd);
    plain_.clear();
}

bool Server::acceptTls(u64 now)
{
    bool any = false;
    // Past the limit, new connections wait in the listen queue until one
    // ends (browsers open several at once; handshakes take a moment).
    while ((int)live_.size() < kMaxConnections) {
        sockaddr_in from;
        socklen_t len = sizeof from;
        const int fd = accept(listenFd_, (sockaddr*)&from, &len);
        if (fd < 0) break;
        any = true;
        setNonBlocking(fd);
        Conn* c = new Conn();
        c->fd = fd;
        c->peer = inet_ntoa(from.sin_addr);
        c->lastActive = c->started = now;
        mbedtls_ssl_init(&c->ssl);
        // ~33 KB each (a 16 KB record buffer each way), freed as soon as it closes.
        if (mbedtls_ssl_setup(&c->ssl, tls_->conf()) != 0) {
            mbedtls_ssl_free(&c->ssl);
            close(fd);
            delete c;
            continue;
        }
        mbedtls_ssl_set_bio(&c->ssl, &c->fd, bioSend, bioRecv, nullptr);
        live_.push_back(c);
        LightLock_Lock(&lock_);
        conns_.push_back(c);
        LightLock_Unlock(&lock_);
    }
    return any;
}

void Server::finishTls(Conn* c)
{
    mbedtls_ssl_free(&c->ssl);
    if (c->fd >= 0) close(c->fd);
    c->fd = -1;
    std::string().swap(c->wbuf);
    LightLock_Lock(&lock_);
    c->sent = true;
    c->closed = true;   // from here on it belongs to the main thread
    LightLock_Unlock(&lock_);
}

bool Server::fail(Conn& c, int error)
{
    LightLock_Lock(&lock_);
    stats_.lastError = error;
    stats_.lastErrorPhase = (int)c.phase;
    LightLock_Unlock(&lock_);
    return false;
}

bool Server::stepTls(Conn& c, u64 now, bool& progress)
{
    if (c.phase == Conn::Handshake) {
        const int r = mbedtls_ssl_handshake(&c.ssl);
        if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) {
            // An abbreviated (resumed) handshake gets this far without any
            // key-exchange math.
            if (c.ssl.handshake && c.ssl.handshake->resume) c.resumed = true;
            return !expired(now, c.lastActive, kIdleMs);
        }
        const int ms = (int)(osGetTime() - c.started);
        LightLock_Lock(&lock_);
        if (r != 0) stats_.failed++;
        else if (c.resumed) { stats_.resumed++; stats_.lastResumedMs = ms; }
        else { stats_.full++; stats_.lastFullMs = ms; stats_.maxFullMs = std::max(stats_.maxFullMs, ms); }
        LightLock_Unlock(&lock_);
        if (r != 0) return fail(c, r);
        c.phase = Conn::Open;
        c.lastActive = now;
        progress = true;
    }
    if (c.phase == Conn::Open) {
        // What the browser sends: the request.
        for (;;) {
            // Past the limit, wait for the main thread: it either admits an
            // upload (raising the limit) or answers 413. (Once it answers,
            // the rest is read and dropped.)
            LightLock_Lock(&lock_);
            const bool full = !c.responded && c.in.size() > c.limit;
            LightLock_Unlock(&lock_);
            if (full) break;
            unsigned char buf[4096];
            const int r = mbedtls_ssl_read(&c.ssl, buf, sizeof buf);
            if (r > 0) {
                LightLock_Lock(&lock_);
                // Past the limit the main thread answers 413; the rest is dropped.
                if (!c.responded && c.in.size() <= c.limit) c.in.append((const char*)buf, (size_t)r);
                LightLock_Unlock(&lock_);
                c.lastActive = now;
                progress = true;
                continue;
            }
            if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) break;
            return fail(c, r);   // closed by the browser (0, close_notify) or an error
        }
        // What goes back: a few records a pass.
        for (int records = 0; records < 4; records++) {
            if (c.wpos >= c.wbuf.size()) {
                LightLock_Lock(&lock_);
                const size_t take = std::min(c.out.size(), kRecord);
                c.wbuf.assign(c.out, 0, take);
                c.out.erase(0, take);
                const bool done = take == 0 && c.responded && c.outDone;
                if (done) c.sent = true;
                LightLock_Unlock(&lock_);
                c.wpos = 0;
                if (done) {
                    c.phase = Conn::Notify;
                    break;
                }
                if (take == 0) break;   // waiting for the main thread
            }
            const int r = mbedtls_ssl_write(&c.ssl, (const unsigned char*)c.wbuf.data() + c.wpos, c.wbuf.size() - c.wpos);
            if (r > 0) {
                c.wpos += (size_t)r;
                c.lastActive = now;
                progress = true;
                continue;
            }
            if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) break;
            return fail(c, r);
        }
    }
    if (c.phase == Conn::Notify) {
        const int r = mbedtls_ssl_close_notify(&c.ssl);
        if (r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE) return !expired(now, c.lastActive, kIdleMs);
        // Sent: say so, then wait briefly for the browser to hang up, so
        // closing can't throw away the end of the response.
        shutdown(c.fd, SHUT_WR);
        c.phase = Conn::Linger;
        c.lastActive = now;
        progress = true;
    }
    if (c.phase == Conn::Linger) {
        char buf[1024];
        for (;;) {
            const ssize_t n = recv(c.fd, buf, sizeof buf, 0);
            if (n > 0) continue;
            if (n == 0 || !wouldBlock()) return false;
            break;
        }
        return !expired(now, c.lastActive, kLingerMs);
    }
    return !expired(now, c.lastActive, kIdleMs);
}

bool Server::acceptPlain(u64 now)
{
    if (httpFd_ < 0) return false;
    bool any = false;
    while ((int)plain_.size() < kMaxPlain) {
        sockaddr_in from;
        socklen_t len = sizeof from;
        const int fd = accept(httpFd_, (sockaddr*)&from, &len);
        if (fd < 0) break;
        any = true;
        setNonBlocking(fd);
        auto p = std::make_unique<Plain>();
        p->fd = fd;
        p->lastActive = now;
        plain_.push_back(std::move(p));
    }
    return any;
}

bool Server::stepPlain(Plain& p, u64 now, bool& progress)
{
    char buf[1024];
    if (p.lingering) {
        for (;;) {
            const ssize_t n = recv(p.fd, buf, sizeof buf, 0);
            if (n > 0) continue;
            if (n == 0 || !wouldBlock()) return false;
            break;
        }
        return !expired(now, p.lastActive, kLingerMs);
    }
    if (p.out.empty()) {
        for (;;) {
            const ssize_t n = recv(p.fd, buf, sizeof buf, 0);
            if (n > 0) {
                p.in.append(buf, (size_t)n);
                p.lastActive = now;
                progress = true;
                if (p.in.size() >= 4096) break;
                continue;
            }
            if (n == 0 || !wouldBlock()) return false;
            break;
        }
        p.out = web::httpsRedirect(p.in, ip_, port_);
        if (p.out.empty()) return !expired(now, p.lastActive, kIdleMs);
    }
    while (p.pos < p.out.size()) {
        const ssize_t n = send(p.fd, p.out.data() + p.pos, p.out.size() - p.pos, 0);
        if (n > 0) {
            p.pos += (size_t)n;
            p.lastActive = now;
            progress = true;
            continue;
        }
        if (n < 0 && wouldBlock()) return !expired(now, p.lastActive, kIdleMs);
        return false;
    }
    shutdown(p.fd, SHUT_WR);
    p.lingering = true;
    p.lastActive = now;
    return true;
}

} // namespace transfer
