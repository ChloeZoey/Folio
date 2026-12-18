#pragma once
// HTTPS for Wi-Fi transfer: the console's own certificate and the TLS
// settings the server uses (see TransferServer.hpp).
//
// Identity is a self-signed ECDSA P-256 certificate for the console's IP
// address (a subjectAltName iPAddress entry, which Chromium requires). The
// key is made once and kept in the data folder (transfer-tls.pem, through
// PrivateStore: encrypted when data encryption is on), so the browser's
// "proceed anyway" exception keeps working from one session to the next. A
// new certificate is issued with the same key when the address changes or
// the certificate nears its end (they last 825 days, Apple's limit).
//
// TlsConfig holds what every connection shares: TLS 1.2 only, ECDHE-ECDSA
// with ChaCha20-Poly1305 or AES-GCM, session tickets and a session cache (a
// browser's next connections skip the expensive part of the handshake).
// It's made on the main thread and then used only by the server's worker.

#include <cstdint>
#include <string>

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/pk.h>
#include <mbedtls/ssl.h>
#include <mbedtls/ssl_cache.h>
#include <mbedtls/ssl_ticket.h>
#include <mbedtls/x509_crt.h>

namespace transfer {

// mbedtls's random generator, seeded from the console's (PS).
class Random {
public:
    Random();
    ~Random();
    Random(const Random&) = delete;
    Random& operator=(const Random&) = delete;
    bool ok() const { return ok_; }
    static int generate(void* self, unsigned char* out, size_t len);

private:
    mbedtls_ctr_drbg_context drbg_;
    bool ok_ = false;
};

class Identity {
public:
    // `persist`: load and save the file (false: in memory only, for measuring).
    explicit Identity(bool persist = true);
    ~Identity();
    Identity(const Identity&) = delete;
    Identity& operator=(const Identity&) = delete;

    // Ready to serve at `ip` (prepare(ip) has succeeded).
    bool readyFor(const std::string& ip) const { return ready_ && ip_ == ip; }
    // Loads the saved key and certificate; makes a key if there is none and
    // a certificate if the saved one names another address or is old. The
    // first time takes a moment (key and signature math): run it behind
    // App::runBusy. False if something failed (see error()).
    bool prepare(const std::string& ip);
    // Throws the key and certificate away (and the saved file): the next
    // prepare() makes new ones.
    void renew();

    // The start of the certificate's SHA-256 fingerprint, for the 3DS screen.
    const std::string& fingerprint() const { return fingerprint_; }
    const char* error() const { return error_; }
    mbedtls_x509_crt* cert() { return &cert_; }
    mbedtls_pk_context* key() { return &key_; }

    // How long the last prepare() took doing math (ms), for measuring.
    uint64_t lastMakeMs() const { return lastMakeMs_; }
    bool madeKey() const { return madeKey_; }

private:
    bool load();
    bool makeKey(Random& rng);
    bool issue(Random& rng, const std::string& ip, int64_t now);
    bool save();
    void clear();

    mbedtls_pk_context key_;
    mbedtls_x509_crt cert_;
    bool persist_;
    bool hasKey_ = false, hasCert_ = false, loaded_ = false, ready_ = false, madeKey_ = false;
    std::string ip_;            // the certificate's address
    int64_t issuedAt_ = 0;      // unix time the certificate was made
    std::string keyPem_, certPem_;
    std::string fingerprint_;
    const char* error_ = "";
    uint64_t lastMakeMs_ = 0;
};

// Debug builds: times the handshake math (P-256 and X25519 key exchange,
// ECDSA signing) and returns a report.
std::string benchmark();

class TlsConfig {
public:
    TlsConfig();
    ~TlsConfig();
    TlsConfig(const TlsConfig&) = delete;
    TlsConfig& operator=(const TlsConfig&) = delete;

    // False if mbedtls refused something. `id` must outlive this.
    bool setup(Identity& id);
    const mbedtls_ssl_config* conf() const { return &conf_; }

private:
    Random rng_;
    mbedtls_ssl_config conf_;
    mbedtls_ssl_ticket_context ticket_;
    mbedtls_ssl_cache_context cache_;
};

} // namespace transfer
