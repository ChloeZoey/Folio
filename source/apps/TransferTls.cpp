#include "apps/TransferTls.hpp"

#include <3ds.h>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <vector>

#include <mbedtls/ecdh.h>
#include <mbedtls/ecdsa.h>
#include <mbedtls/oid.h>
#include <mbedtls/pem.h>
#include <mbedtls/platform_util.h>
#include <mbedtls/sha256.h>
#include <mbedtls/x509_csr.h>

#include "apps/TransferMath.hpp"
#include "core/Crypto.hpp"
#include "core/PrivateStore.hpp"
#include "core/Storage.hpp"

namespace transfer {

namespace {
const char* const kFile = "transfer-tls.pem";
const char* const kCertBegin = "-----BEGIN CERTIFICATE-----\n";
const char* const kCertEnd = "-----END CERTIFICATE-----\n";
constexpr int64_t kDay = 86400;
// Apple refuses server certificates valid for longer than 825 days, even
// self-signed ones; a new one is issued (same key) a month before the end.
constexpr int64_t kValidDays = 825;
constexpr int64_t kBackdateDays = 2;   // the 3DS clock is local time, and may be a little off
constexpr int64_t kRenewDays = kValidDays - kBackdateDays - 30;

int entropy(void*, unsigned char* out, size_t len)
{
    const std::vector<uint8_t> r = crypto::randomBytes(len);
    memcpy(out, r.data(), len);
    return 0;
}

// The public key in DER, to tell whether a certificate belongs to a key
// without the (slow) math of mbedtls_pk_check_pair.
std::string publicDer(mbedtls_pk_context* pk)
{
    unsigned char buf[200];
    const int n = mbedtls_pk_write_pubkey_der(pk, buf, sizeof buf);
    return n > 0 ? std::string((const char*)buf + sizeof buf - n, (size_t)n) : std::string();
}
} // namespace

// ------------------------------------------------------------------ Random
Random::Random()
{
    mbedtls_ctr_drbg_init(&drbg_);
    static const char kPersonal[] = "Folio transfer";
    ok_ = mbedtls_ctr_drbg_seed(&drbg_, entropy, nullptr, (const unsigned char*)kPersonal, sizeof kPersonal - 1) == 0;
}

Random::~Random() { mbedtls_ctr_drbg_free(&drbg_); }

int Random::generate(void* self, unsigned char* out, size_t len)
{
    return mbedtls_ctr_drbg_random(&((Random*)self)->drbg_, out, len);
}

// ---------------------------------------------------------------- Identity
Identity::Identity(bool persist) : persist_(persist)
{
    mbedtls_pk_init(&key_);
    mbedtls_x509_crt_init(&cert_);
}

Identity::~Identity() { clear(); mbedtls_pk_free(&key_); mbedtls_x509_crt_free(&cert_); }

void Identity::clear()
{
    mbedtls_pk_free(&key_);
    mbedtls_pk_init(&key_);
    mbedtls_x509_crt_free(&cert_);
    mbedtls_x509_crt_init(&cert_);
    if (!keyPem_.empty()) mbedtls_platform_zeroize(&keyPem_[0], keyPem_.size());
    keyPem_.clear();
    certPem_.clear();
    hasKey_ = hasCert_ = ready_ = false;
    ip_.clear();
    issuedAt_ = 0;
    fingerprint_.clear();
}

bool Identity::load()
{
    std::string text;
    if (secure::read(kFile, text) != secure::Read::Ok) return false;
    // "folio-tls <ip> <issued>\n" then the key and the certificate in PEM.
    char ip[32] = "";
    long long issued = 0;
    if (sscanf(text.c_str(), "folio-tls %31s %lld", ip, &issued) != 2) return false;
    const size_t certAt = text.find(kCertBegin);
    if (certAt == std::string::npos) return false;
    const std::string keyPem = text.substr(0, certAt);
    const std::string certPem = text.substr(certAt);
    mbedtls_platform_zeroize(&text[0], text.size());
    // PEM parsing wants the terminating NUL counted in the length.
    if (mbedtls_pk_parse_key(&key_, (const unsigned char*)keyPem.c_str(), keyPem.size() + 1, nullptr, 0) != 0 ||
        mbedtls_pk_get_type(&key_) != MBEDTLS_PK_ECKEY || mbedtls_pk_ec(key_)->grp.id != MBEDTLS_ECP_DP_SECP256R1) {
        clear();
        return false;
    }
    hasKey_ = true;
    keyPem_ = keyPem.substr(keyPem.find("-----BEGIN"));
    if (mbedtls_x509_crt_parse(&cert_, (const unsigned char*)certPem.c_str(), certPem.size() + 1) == 0 &&
        publicDer(&cert_.pk) == publicDer(&key_)) {
        hasCert_ = true;
        certPem_ = certPem;
        ip_ = ip;
        issuedAt_ = issued;
    } else {
        mbedtls_x509_crt_free(&cert_);
        mbedtls_x509_crt_init(&cert_);
    }
    return true;
}

bool Identity::makeKey(Random& rng)
{
    if (mbedtls_pk_setup(&key_, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY)) != 0 ||
        mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(key_), Random::generate, &rng) != 0)
        return false;
    unsigned char pem[600];
    if (mbedtls_pk_write_key_pem(&key_, pem, sizeof pem) != 0) return false;
    keyPem_ = (const char*)pem;
    mbedtls_platform_zeroize(pem, sizeof pem);
    hasKey_ = true;
    madeKey_ = true;
    return true;
}

bool Identity::issue(Random& rng, const std::string& ip, int64_t now)
{
    const std::vector<uint8_t> san = web::subjectAltNameIp(ip);
    if (san.empty()) return false;
    // id-kp-serverAuth only (Apple requires the extension).
    static const unsigned char kEku[] = {0x30, 0x0A, 0x06, 0x08, 0x2B, 0x06, 0x01, 0x05, 0x05, 0x07, 0x03, 0x01};
    const std::string name = "CN=Folio on 3DS " + ip + ",O=Folio";
    const std::string from = web::x509Time(now - kBackdateDays * kDay);
    const std::string to = web::x509Time(now - kBackdateDays * kDay + kValidDays * kDay);

    mbedtls_x509write_cert crt;
    mbedtls_x509write_crt_init(&crt);
    mbedtls_mpi serial;
    mbedtls_mpi_init(&serial);
    // A random serial: Firefox refuses two different certificates with the
    // same issuer and serial, which a new key or address would otherwise make.
    std::vector<uint8_t> sn = crypto::randomBytes(16);
    sn[0] = (uint8_t)((sn[0] & 0x7F) | 0x10);   // positive, full length
    unsigned char der[1024];
    int len = -1;
    if (mbedtls_mpi_read_binary(&serial, sn.data(), sn.size()) == 0) {
        mbedtls_x509write_crt_set_version(&crt, MBEDTLS_X509_CRT_VERSION_3);
        mbedtls_x509write_crt_set_md_alg(&crt, MBEDTLS_MD_SHA256);
        mbedtls_x509write_crt_set_subject_key(&crt, &key_);
        mbedtls_x509write_crt_set_issuer_key(&crt, &key_);
        if (mbedtls_x509write_crt_set_serial(&crt, &serial) == 0 &&
            mbedtls_x509write_crt_set_subject_name(&crt, name.c_str()) == 0 &&
            mbedtls_x509write_crt_set_issuer_name(&crt, name.c_str()) == 0 &&
            mbedtls_x509write_crt_set_validity(&crt, from.c_str(), to.c_str()) == 0 &&
            mbedtls_x509write_crt_set_basic_constraints(&crt, 0, -1) == 0 &&
            mbedtls_x509write_crt_set_key_usage(&crt, MBEDTLS_X509_KU_DIGITAL_SIGNATURE) == 0 &&
            mbedtls_x509write_crt_set_extension(&crt, MBEDTLS_OID_EXTENDED_KEY_USAGE,
                                                MBEDTLS_OID_SIZE(MBEDTLS_OID_EXTENDED_KEY_USAGE), 0, kEku,
                                                sizeof kEku) == 0 &&
            mbedtls_x509write_crt_set_extension(&crt, MBEDTLS_OID_SUBJECT_ALT_NAME,
                                                MBEDTLS_OID_SIZE(MBEDTLS_OID_SUBJECT_ALT_NAME), 0, san.data(),
                                                san.size()) == 0 &&
            mbedtls_x509write_crt_set_subject_key_identifier(&crt) == 0)
            len = mbedtls_x509write_crt_der(&crt, der, sizeof der, Random::generate, &rng);
    }
    mbedtls_mpi_free(&serial);
    mbedtls_x509write_crt_free(&crt);
    if (len <= 0) return false;
    const unsigned char* p = der + sizeof der - len;

    mbedtls_x509_crt_free(&cert_);
    mbedtls_x509_crt_init(&cert_);
    if (mbedtls_x509_crt_parse_der(&cert_, p, (size_t)len) != 0) return false;
    unsigned char pem[1600];
    size_t olen = 0;
    if (mbedtls_pem_write_buffer(kCertBegin, kCertEnd, p, (size_t)len, pem, sizeof pem, &olen) != 0) return false;
    certPem_ = (const char*)pem;
    ip_ = ip;
    issuedAt_ = now;
    hasCert_ = true;
    return true;
}

bool Identity::save()
{
    std::string text = "folio-tls " + ip_ + " " + std::to_string((long long)issuedAt_) + "\n" + keyPem_ + certPem_;
    const bool ok = secure::write(kFile, text);
    mbedtls_platform_zeroize(&text[0], text.size());
    return ok;
}

bool Identity::prepare(const std::string& ip)
{
    error_ = "";
    ready_ = false;
    lastMakeMs_ = 0;
    madeKey_ = false;
    if (!loaded_) {
        loaded_ = true;
        if (!persist_ || !load()) clear();
    }
    const int64_t now = (int64_t)time(nullptr);
    const bool fresh = hasCert_ && ip_ == ip && now >= issuedAt_ - kDay && now < issuedAt_ + kRenewDays * kDay;
    if (!fresh) {
        Random rng;
        const u64 t0 = osGetTime();
        if (!rng.ok()) {
            error_ = "The random number generator didn't start.";
            return false;
        }
        if (!hasKey_ && !makeKey(rng)) {
            clear();
            error_ = "Couldn't make a key for HTTPS.";
            return false;
        }
        if (!issue(rng, ip, now)) {
            error_ = "Couldn't make a certificate for HTTPS.";
            return false;
        }
        lastMakeMs_ = osGetTime() - t0;
        if (persist_) save();   // if it can't be saved (data locked), it still serves this time
    }
    unsigned char hash[32];
    mbedtls_sha256_ret(cert_.raw.p, cert_.raw.len, hash, 0);
    fingerprint_ = web::fingerprintText(hash, 8);
    ready_ = true;
    return true;
}

void Identity::renew()
{
    clear();
    loaded_ = true;   // nothing to load: make new ones
    if (persist_) {   // gone before the new one is saved (the removal is queued)
        storage::removeFile(storage::path(kFile));
        storage::flush();
    }
}

// --------------------------------------------------------------- TlsConfig
TlsConfig::TlsConfig()
{
    mbedtls_ssl_config_init(&conf_);
    mbedtls_ssl_ticket_init(&ticket_);
    mbedtls_ssl_cache_init(&cache_);
}

TlsConfig::~TlsConfig()
{
    mbedtls_ssl_cache_free(&cache_);
    mbedtls_ssl_ticket_free(&ticket_);
    mbedtls_ssl_config_free(&conf_);
}

bool TlsConfig::setup(Identity& id)
{
    // ChaCha20 first: without AES instructions it's the faster cipher on the
    // 3DS's ARM11.
    static const int kSuites[] = {
        MBEDTLS_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256,
        MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,
        MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384,
        0,
    };
    static const mbedtls_ecp_group_id kCurves[] = {MBEDTLS_ECP_DP_SECP256R1, MBEDTLS_ECP_DP_NONE};
    if (!rng_.ok()) return false;
    if (mbedtls_ssl_config_defaults(&conf_, MBEDTLS_SSL_IS_SERVER, MBEDTLS_SSL_TRANSPORT_STREAM,
                                    MBEDTLS_SSL_PRESET_DEFAULT) != 0)
        return false;
    mbedtls_ssl_conf_rng(&conf_, Random::generate, &rng_);
    mbedtls_ssl_conf_min_version(&conf_, MBEDTLS_SSL_MAJOR_VERSION_3, MBEDTLS_SSL_MINOR_VERSION_3);
    mbedtls_ssl_conf_max_version(&conf_, MBEDTLS_SSL_MAJOR_VERSION_3, MBEDTLS_SSL_MINOR_VERSION_3);
    mbedtls_ssl_conf_ciphersuites(&conf_, kSuites);
    mbedtls_ssl_conf_curves(&conf_, kCurves);
    if (mbedtls_ssl_conf_own_cert(&conf_, id.cert(), id.key()) != 0) return false;
    // Resumption: a browser's later connections (every response closes its
    // connection) skip the key exchange and the signature.
    if (mbedtls_ssl_ticket_setup(&ticket_, Random::generate, &rng_, MBEDTLS_CIPHER_AES_256_GCM, 86400) != 0)
        return false;
    mbedtls_ssl_conf_session_tickets_cb(&conf_, mbedtls_ssl_ticket_write, mbedtls_ssl_ticket_parse, &ticket_);
    mbedtls_ssl_cache_set_max_entries(&cache_, 16);
    mbedtls_ssl_conf_session_cache(&conf_, &cache_, mbedtls_ssl_cache_get, mbedtls_ssl_cache_set);
    return true;
}

// --------------------------------------------------------------- benchmark
#ifndef FOLIO_AUTOOPEN
std::string benchmark() { return ""; }
#else
std::string benchmark()
{
    Random rng;
    std::string out;
    auto ms = [](u64 ticks) { return (double)ticks * 1000.0 / SYSCLOCK_ARM11; };
    char line[160];
    for (mbedtls_ecp_group_id gid : {MBEDTLS_ECP_DP_SECP256R1, MBEDTLS_ECP_DP_CURVE25519}) {
        mbedtls_ecp_group grp;
        mbedtls_ecp_group_init(&grp);
        mbedtls_ecp_group_load(&grp, gid);
        mbedtls_mpi d1, d2, z;
        mbedtls_ecp_point q1, q2;
        mbedtls_mpi_init(&d1); mbedtls_mpi_init(&d2); mbedtls_mpi_init(&z);
        mbedtls_ecp_point_init(&q1); mbedtls_ecp_point_init(&q2);
        mbedtls_ecdh_gen_public(&grp, &d2, &q2, Random::generate, &rng);   // the browser's
        // Twice each: the first P-256 base-point multiplication builds a table.
        u64 gen[2], shared[2];
        for (int i = 0; i < 2; i++) {
            u64 t = svcGetSystemTick();
            mbedtls_ecdh_gen_public(&grp, &d1, &q1, Random::generate, &rng);
            gen[i] = svcGetSystemTick() - t;
            t = svcGetSystemTick();
            mbedtls_ecdh_compute_shared(&grp, &z, &q2, &d1, Random::generate, &rng);
            shared[i] = svcGetSystemTick() - t;
        }
        snprintf(line, sizeof line, "%s: keygen %.1f / %.1f ms, shared %.1f / %.1f ms\n",
                 gid == MBEDTLS_ECP_DP_SECP256R1 ? "P-256" : "X25519", ms(gen[0]), ms(gen[1]), ms(shared[0]),
                 ms(shared[1]));
        out += line;
        mbedtls_mpi_free(&d1); mbedtls_mpi_free(&d2); mbedtls_mpi_free(&z);
        mbedtls_ecp_point_free(&q1); mbedtls_ecp_point_free(&q2);
        mbedtls_ecp_group_free(&grp);
    }
    mbedtls_ecdsa_context ec;
    mbedtls_ecdsa_init(&ec);
    u64 t = svcGetSystemTick();
    mbedtls_ecdsa_genkey(&ec, MBEDTLS_ECP_DP_SECP256R1, Random::generate, &rng);
    const u64 keygen = svcGetSystemTick() - t;
    unsigned char hash[32] = {1, 2, 3}, sig[80];
    size_t slen = 0;
    u64 sign[2];
    for (int i = 0; i < 2; i++) {
        hash[0] = (unsigned char)i;
        t = svcGetSystemTick();
        mbedtls_ecdsa_write_signature(&ec, MBEDTLS_MD_SHA256, hash, 32, sig, &slen, Random::generate, &rng);
        sign[i] = svcGetSystemTick() - t;
    }
    mbedtls_ecdsa_free(&ec);
    snprintf(line, sizeof line, "ECDSA P-256: genkey %.1f ms, sign %.1f / %.1f ms\n", ms(keygen), ms(sign[0]),
             ms(sign[1]));
    out += line;
    // The whole first-time setup: a key and a signed certificate.
    Identity id(false);
    t = svcGetSystemTick();
    id.prepare("192.168.1.20");
    snprintf(line, sizeof line, "Identity (key + certificate): %.1f ms %s\n", ms(svcGetSystemTick() - t), id.error());
    out += line;
    return out;
}
#endif

} // namespace transfer
