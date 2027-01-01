/* A TLS client on AWS-LC for the I/O thread: TLS 1.2 and 1.3, bytes in and bytes out, no sockets.
 *
 * Modelled on pkg/tls/awslc/tls_shim.c of the Blood repository, whose certificate rules it keeps. That one speaks
 * only TLS 1.3 and needs a newer compiler.
 *
 * - It trusts only what awstls_anchor is given. It never loads AWS-LC's own default paths or files.
 * - Certificates that awstls_extra adds help to build a chain and are never trusted by themselves.
 * - A client belongs to one thread. It lives until it and all its connections are freed, in any order.
 * - It keeps no pointer of the caller, prints nothing, and leaves AWS-LC's error queue empty.
 */

#include <stdint.h>
#include <stddef.h>

/* The version of the libraries in vendor/. The build stops when the headers are of another one. */
#define AWSTLS_WANTED "5.19.0"

enum { SHAKING = 0, OPEN = 1, CLOSED = 2, FAILED = 3 };
enum { WHY_NONE = 0, WHY_CERT = 1, WHY_ALERT = 2, WHY_PROTOCOL = 3 };
enum { TAKE_WIRE = 0, TAKE_PLAIN = 1, TAKE_CERTS = 2, TAKE_TEXT = 3 };

/* The same fields in native.blood. */
typedef struct {
    uint32_t version;
    uint32_t suite;
    uint32_t group;
    uint32_t extended; /* TLS 1.3, or TLS 1.2 with an extended master secret */
    uint32_t why;
    uint32_t code;
    uint32_t depth;
    uint32_t spare;
    uint64_t wire;
    uint64_t plain;
    uint64_t certs;
    uint64_t text;
} awstls_info;

_Static_assert(sizeof(awstls_info) == 64u, "awstls_info is 64 bytes in native.blood too");

#if !((defined(_WIN32) || defined(__linux__)) && (defined(__x86_64__) || defined(_M_X64)))

/* No library is vendored for this system: the caller says so and connects nowhere. */
int32_t awstls_version(uint8_t *out, size_t cap) { (void)out; (void)cap; return 0; }
uint64_t awstls_client(uint32_t insecure) { (void)insecure; return 0u; }
void awstls_client_free(uint64_t client) { (void)client; }
int32_t awstls_roots(uint64_t client) { (void)client; return 0; }
int32_t awstls_anchor(uint64_t client, const uint8_t *der, size_t len, uint32_t ca_only) { (void)client; (void)der; (void)len; (void)ca_only; return 0; }
int32_t awstls_deny(uint64_t client, const uint8_t *der, size_t len) { (void)client; (void)der; (void)len; return 0; }
int32_t awstls_extra(uint64_t client, const uint8_t *der, size_t len) { (void)client; (void)der; (void)len; return 0; }
void awstls_forget(uint64_t client) { (void)client; }
uint64_t awstls_open(uint64_t client, uint32_t kind, const uint8_t *name, size_t name_len, const uint8_t *alpn, size_t alpn_len, int64_t now) {
    (void)client; (void)kind; (void)name; (void)name_len; (void)alpn; (void)alpn_len; (void)now; return 0u;
}
int32_t awstls_feed(uint64_t conn, const uint8_t *in, size_t len) { (void)conn; (void)in; (void)len; return FAILED; }
int32_t awstls_seal(uint64_t conn, const uint8_t *in, size_t len) { (void)conn; (void)in; (void)len; return FAILED; }
int32_t awstls_bye(uint64_t conn) { (void)conn; return FAILED; }
void awstls_state(uint64_t conn, awstls_info *out) { (void)conn; (void)out; }
uint64_t awstls_take(uint64_t conn, uint32_t which, uint8_t *out, size_t cap) { (void)conn; (void)which; (void)out; (void)cap; return 0u; }
void awstls_free(uint64_t conn) { (void)conn; }

#else

#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <openssl/base.h>
#include <openssl/bio.h>
#include <openssl/ec.h>
#include <openssl/ec_key.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/mem.h>
#include <openssl/nid.h>
#include <openssl/rsa.h>
#include <openssl/sha.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>

#ifndef OPENSSL_IS_AWSLC
#error "pkg/awstls/vendor must hold AWS-LC"
#endif
#ifdef OPENSSL_NO_THREADS
#error "AWS-LC must be built with threads: pages use several"
#endif

/* The numbers of fault() in certs of client.blood. */
enum {
    CERT_BAD_ENCODING = 0, CERT_NOT_VERSION3, CERT_UNSUPPORTED_KEY, CERT_UNSUPPORTED_SIGNATURE, CERT_BAD_SIGNATURE,
    CERT_NOT_YET_VALID, CERT_EXPIRED, CERT_UNKNOWN_ISSUER, CERT_NOT_CA, CERT_CA_AS_LEAF, CERT_PATH_LEN_EXCEEDED,
    CERT_CHAIN_TOO_DEEP, CERT_KEY_USAGE, CERT_EXTENDED_KEY_USAGE, CERT_UNKNOWN_CRITICAL_EXT, CERT_NAME_MISMATCH,
    CERT_NAME_CONSTRAINTS
};

#define MAX_CERT_LIST 65536u
#define MAX_CERTS 32u
#define MAX_EXTRA 256u
/* One server certificate and up to 7 more below the root. */
#define MAX_DEPTH 7
/* Handshake messages in a row after the handshake, without data between them. */
#define MAX_IDLE 32u
#define MAX_SEAL (16384u * 64u)

/* Only authenticated encryption with a fresh key for each connection. */
static const char SUITES12[] =
    "ECDHE-ECDSA-AES128-GCM-SHA256:ECDHE-RSA-AES128-GCM-SHA256:"
    "ECDHE-ECDSA-AES256-GCM-SHA384:ECDHE-RSA-AES256-GCM-SHA384:"
    "ECDHE-ECDSA-CHACHA20-POLY1305:ECDHE-RSA-CHACHA20-POLY1305";
static const char SUITES13[] = "TLS_AES_128_GCM_SHA256:TLS_AES_256_GCM_SHA384:TLS_CHACHA20_POLY1305_SHA256";
static const char GROUPS[] = "X25519:P-256:P-384";
/* The PKCS#1 ones sign TLS 1.2 handshakes and certificates; TLS 1.3 handshakes refuse them. No SHA-1. */
static const uint16_t SIGNATURES[] = {
    SSL_SIGN_ECDSA_SECP256R1_SHA256, SSL_SIGN_RSA_PSS_RSAE_SHA256, SSL_SIGN_RSA_PKCS1_SHA256,
    SSL_SIGN_ECDSA_SECP384R1_SHA384, SSL_SIGN_RSA_PSS_RSAE_SHA384, SSL_SIGN_RSA_PKCS1_SHA384,
    SSL_SIGN_RSA_PSS_RSAE_SHA512, SSL_SIGN_RSA_PKCS1_SHA512, SSL_SIGN_ED25519
};

typedef struct { uint8_t *at; size_t len, cap; } bytes;

typedef struct {
    size_t refs;
    int insecure;
    SSL_CTX *ctx;
    STACK_OF(X509) *extra;
    uint8_t (*denied)[SHA256_DIGEST_LENGTH];
    size_t denied_len, denied_cap;
} client;

typedef struct {
    client *owner;
    SSL *ssl;
    BIO *in, *out; /* owned by ssl */
    bytes plain, certs;
    const char *text;
    char words[96];
    int state;
    int verify_err, verify_depth;
    int saw_certs, bad_certs, bad_depth;
    int alert; /* the one the server sent, or -1 */
    unsigned idle;
    uint32_t why, code, depth;
} conn;

static client *client_of(uint64_t h) { return (client *)(uintptr_t)h; }
static conn *conn_of(uint64_t h) { return (conn *)(uintptr_t)h; }

static int put(bytes *b, const uint8_t *from, size_t n) {
    if (n == 0u) return 1;
    if (n > SIZE_MAX / 2u - b->len) return 0;
    if (b->cap - b->len < n) {
        size_t cap = b->cap < 4096u ? 4096u : b->cap * 2u;
        if (cap < b->len + n) cap = b->len + n;
        uint8_t *at = malloc(cap);
        if (at == NULL) return 0;
        if (b->len > 0u) memcpy(at, b->at, b->len);
        if (b->at != NULL) { OPENSSL_cleanse(b->at, b->len); free(b->at); }
        b->at = at;
        b->cap = cap;
    }
    memcpy(b->at + b->len, from, n);
    b->len += n;
    return 1;
}

static void drop(bytes *b) {
    if (b->at != NULL) { OPENSSL_cleanse(b->at, b->len); free(b->at); }
    memset(b, 0, sizeof(*b));
}

/* ---- Strict DER of the outer parts of a certificate, as tls_shim.c checks it (X.690 8.1, 8.6, 10.1, 10.2, 11.2). */

static int der_tag_ok(uint8_t tag) {
    if ((tag & 0xc0u) != 0u) return 1;
    int constructed = (tag & 0x20u) != 0u;
    switch (tag & 0x1fu) {
        case 0u: case 15u: return 0;
        case 8u: case 11u: case 16u: case 17u: case 29u: return constructed;
        default: return !constructed;
    }
}

static int der_next(const uint8_t *b, size_t end, size_t *at, uint8_t *tag, size_t *from, size_t *to) {
    size_t p = *at;
    if (p > end || end - p < 2u) return 0;
    uint8_t t = b[p];
    if ((t & 0x1fu) == 0x1fu || !der_tag_ok(t)) return 0;
    uint8_t first = b[p + 1u];
    if (first == 0x80u || first == 0xffu) return 0;
    size_t count = 0u, len = first;
    if (first > 0x80u) {
        count = first & 0x7fu;
        if (count > 4u || end - (p + 2u) < count || b[p + 2u] == 0u) return 0;
        len = 0u;
        for (size_t i = 0u; i < count; i++) len = (len << 8) | b[p + 2u + i];
        if (len < 0x80u) return 0;
    }
    size_t start = p + 2u + count;
    if (len > end - start) return 0;
    *tag = t;
    *from = start;
    *to = start + len;
    *at = start + len;
    return 1;
}

static int der_want(const uint8_t *b, size_t end, size_t *at, uint8_t want, size_t *from, size_t *to) {
    uint8_t tag = 0u;
    size_t p = *at;
    if (!der_next(b, end, &p, &tag, from, to) || tag != want) return 0;
    *at = p;
    return 1;
}

static int der_bits_ok(const uint8_t *b, size_t len) {
    if (len == 0u || b[0] > 7u) return 0;
    if (len == 1u) return b[0] == 0u;
    return b[0] == 0u || (b[len - 1u] & ((1u << b[0]) - 1u)) == 0u;
}

static int der_params_ok(const uint8_t *b, uint8_t tag, size_t from, size_t to, unsigned depth) {
    size_t len = to - from;
    if ((tag & 0x20u) != 0u) {
        if (depth >= 8u) return 0;
        while (from < to) {
            uint8_t t = 0u;
            size_t s = 0u, e = 0u;
            if (!der_next(b, to, &from, &t, &s, &e) || !der_params_ok(b, t, s, e, depth + 1u)) return 0;
        }
        return 1;
    }
    if (tag == 0x03u) return der_bits_ok(b + from, len);
    if (tag == 0x05u) return len == 0u;
    if (tag == 0x06u) return len >= 1u;
    return 1;
}

static int der_cert_ok(const uint8_t *b, size_t len) {
    size_t top = 0u, p = 0u, end = 0u, s = 0u, e = 0u, q = 0u;
    uint8_t tag = 0u;
    if (b == NULL || len == 0u || len > MAX_CERT_LIST) return 0;
    if (!der_want(b, len, &top, 0x30u, &p, &end) || top != len) return 0;
    if (!der_want(b, end, &p, 0x30u, &s, &e)) return 0;
    if (!der_want(b, end, &p, 0x30u, &q, &e)) return 0;
    size_t alg_end = e, oid = 0u, oid_end = 0u;
    if (!der_want(b, alg_end, &q, 0x06u, &oid, &oid_end) || oid == oid_end) return 0;
    if (q != alg_end && (!der_next(b, alg_end, &q, &tag, &s, &e) || q != alg_end || !der_params_ok(b, tag, s, e, 0u))) return 0;
    if (!der_want(b, end, &p, 0x03u, &s, &e)) return 0;
    if (e - s < 2u || b[s] != 0u) return 0;
    return p == end;
}

/* ---- Certificates */

static X509 *parse(const uint8_t *der, size_t len) {
    if (!der_cert_ok(der, len)) return NULL;
    const unsigned char *p = der;
    X509 *x = d2i_X509(NULL, &p, (long)len);
    if (x != NULL && p != der + len) { X509_free(x); x = NULL; }
    return x;
}

static int digest_of(const X509 *x, uint8_t out[SHA256_DIGEST_LENGTH]) {
    unsigned n = 0u;
    return X509_digest(x, EVP_sha256(), out, &n) == 1 && n == SHA256_DIGEST_LENGTH;
}

static int is_denied(const client *cl, const X509 *x) {
    uint8_t d[SHA256_DIGEST_LENGTH];
    if (cl->denied_len == 0u) return 0;
    if (!digest_of(x, d)) return 1;
    for (size_t i = 0u; i < cl->denied_len; i++) if (memcmp(cl->denied[i], d, sizeof(d)) == 0) return 1;
    return 0;
}

/* Keys the engine's own code takes too, and P-521: AWS-LC checks the rest of a key when it reads it. */
static int key_ok(X509 *x) {
    EVP_PKEY *k = X509_get0_pubkey(x);
    if (k == NULL) return 0;
    switch (EVP_PKEY_id(k)) {
        case EVP_PKEY_RSA: { int n = EVP_PKEY_bits(k); return n >= 2048 && n <= 8192; }
        case EVP_PKEY_EC: {
            const EC_KEY *ec = EVP_PKEY_get0_EC_KEY(k);
            int nid = ec == NULL ? NID_undef : EC_GROUP_get_curve_name(EC_KEY_get0_group(ec));
            return nid == NID_X9_62_prime256v1 || nid == NID_secp384r1 || nid == NID_secp521r1;
        }
        case EVP_PKEY_ED25519: return 1;
        default: return 0;
    }
}

/* AWS-LC still takes SHA-1 in a certificate's signature. Browsers don't. */
static int signature_ok(const X509 *x) {
    switch (X509_get_signature_nid(x)) {
        case NID_sha256WithRSAEncryption: case NID_sha384WithRSAEncryption: case NID_sha512WithRSAEncryption:
        case NID_rsassaPss: case NID_ecdsa_with_SHA256: case NID_ecdsa_with_SHA384: case NID_ecdsa_with_SHA512:
        case NID_ED25519: return 1;
        default: return 0;
    }
}

static int issuer_fault(X509 *x) {
    int ca = X509_check_ca(x);
    uint32_t flags = X509_get_extension_flags(x);
    if ((flags & EXFLAG_INVALID) != 0u) return X509_V_ERR_INVALID_EXTENSION;
    if ((flags & EXFLAG_CA) != 0u && ca == 0) return X509_V_ERR_KEYUSAGE_NO_CERTSIGN;
    if (ca != 1 || (flags & EXFLAG_CA) == 0u) return X509_V_ERR_INVALID_CA;
    return X509_V_OK;
}

static int leaf_fault(X509 *x) {
    int ca = X509_check_ca(x);
    uint32_t flags = X509_get_extension_flags(x);
    if ((flags & EXFLAG_INVALID) != 0u) return X509_V_ERR_INVALID_EXTENSION;
    if (ca != 0 || (flags & EXFLAG_CA) != 0u) return X509_V_ERR_INVALID_NON_CA;
    /* UINT32_MAX, every bit, when the certificate doesn't say. */
    uint32_t usage = X509_get_key_usage(x);
    if ((usage & X509v3_KU_DIGITAL_SIGNATURE) == 0u) return X509_V_ERR_KEYUSAGE_NO_DIGITAL_SIGNATURE;
    if (usage != UINT32_MAX && (usage & X509v3_KU_KEY_CERT_SIGN) != 0u) return X509_V_ERR_KEYUSAGE_NO_DIGITAL_SIGNATURE;
    return X509_V_OK;
}

/* One step of X509_verify_cert. It can only turn a yes into a no. */
static int on_step(int ok, X509_STORE_CTX *x) {
    int at = SSL_get_ex_data_X509_STORE_CTX_idx();
    SSL *ssl = at >= 0 ? (SSL *)X509_STORE_CTX_get_ex_data(x, at) : NULL;
    conn *c = ssl != NULL ? (conn *)SSL_get_app_data(ssl) : NULL;
    if (c == NULL) return 0;
    int depth = X509_STORE_CTX_get_error_depth(x);
    if (ok && depth >= 1) {
        int e = issuer_fault(X509_STORE_CTX_get_current_cert(x));
        if (e != X509_V_OK) { X509_STORE_CTX_set_error(x, e); ok = 0; }
    }
    if (!ok) {
        c->verify_err = X509_STORE_CTX_get_error(x);
        c->verify_depth = depth < 0 ? 0 : depth > 255 ? 255 : depth;
    }
    return ok;
}

static int refuse(conn *c, X509_STORE_CTX *x, int err, size_t depth) {
    X509_STORE_CTX_set_error(x, err);
    c->verify_err = err;
    c->verify_depth = depth > 255u ? 255 : (int)depth;
    return 0;
}

static int check_chain(conn *c, X509_STORE_CTX *x) {
    client *cl = c->owner;
    STACK_OF(X509) *chain = X509_STORE_CTX_get0_chain(x);
    size_t n = chain != NULL ? sk_X509_num(chain) : 0u;
    if (n == 0u) return refuse(c, x, X509_V_ERR_UNABLE_TO_GET_ISSUER_CERT_LOCALLY, 0u);
    if (n > MAX_DEPTH + 2u) return refuse(c, x, X509_V_ERR_CERT_CHAIN_TOO_LONG, n - 1u);
    int e = leaf_fault(sk_X509_value(chain, 0u));
    if (e != X509_V_OK) return refuse(c, x, e, 0u);
    for (size_t i = 0u; i < n; i++) {
        X509 *one = sk_X509_value(chain, i);
        if (is_denied(cl, one)) return refuse(c, x, X509_V_ERR_CERT_REVOKED, i);
        if (!key_ok(one)) return refuse(c, x, X509_V_ERR_EE_KEY_TOO_SMALL, i);
        /* Nobody checks the signature of the last one, which is trusted by itself. */
        if (i + 1u < n && !signature_ok(one)) return refuse(c, x, X509_V_ERR_CA_MD_TOO_WEAK, i);
        if (i > 0u && (e = issuer_fault(one)) != X509_V_OK) return refuse(c, x, e, i);
    }
    return 1;
}

/* Called in place of X509_verify_cert, in both versions, before our Finished or any data is sent. */
static int on_verify(X509_STORE_CTX *x, void *arg) {
    (void)arg;
    int at = SSL_get_ex_data_X509_STORE_CTX_idx();
    SSL *ssl = at >= 0 ? (SSL *)X509_STORE_CTX_get_ex_data(x, at) : NULL;
    conn *c = ssl != NULL ? (conn *)SSL_get_app_data(ssl) : NULL;
    if (c == NULL) return 0;
    if (c->owner->insecure) { X509_STORE_CTX_set_error(x, X509_V_OK); return 1; }
    if (!c->saw_certs || c->bad_certs) return refuse(c, x, X509_V_ERR_INVALID_EXTENSION, (size_t)c->bad_depth);

    STACK_OF(X509) *sent = X509_STORE_CTX_get0_untrusted(x);
    STACK_OF(X509) *all = sk_X509_new_null();
    int ok = all != NULL;
    for (size_t i = 0u; ok && sent != NULL && i < sk_X509_num(sent); i++) {
        X509 *one = sk_X509_value(sent, i);
        if (!is_denied(c->owner, one)) ok = sk_X509_push(all, one) != 0u;
    }
    for (size_t i = 0u; ok && i < sk_X509_num(c->owner->extra); i++) {
        X509 *one = sk_X509_value(c->owner->extra, i);
        if (!is_denied(c->owner, one)) ok = sk_X509_push(all, one) != 0u;
    }
    if (!ok) {
        sk_X509_free(all);
        return refuse(c, x, X509_V_ERR_OUT_OF_MEM, 0u);
    }
    X509_STORE_CTX_set0_untrusted(x, all);
    X509_STORE_CTX_set_verify_cb(x, on_step);
    ok = X509_verify_cert(x) == 1 && X509_STORE_CTX_get_error(x) == X509_V_OK && check_chain(c, x);
    if (!ok && c->verify_err == X509_V_OK) {
        c->verify_err = X509_STORE_CTX_get_error(x);
        if (c->verify_err == X509_V_OK) (void)refuse(c, x, X509_V_ERR_UNSPECIFIED, 0u);
    }
    X509_STORE_CTX_set0_untrusted(x, sent);
    sk_X509_free(all);
    return ok;
}

static uint32_t fault_of(int e) {
    switch (e) {
        case X509_V_ERR_CERT_NOT_YET_VALID: return CERT_NOT_YET_VALID;
        case X509_V_ERR_CERT_HAS_EXPIRED: return CERT_EXPIRED;
        case X509_V_ERR_HOSTNAME_MISMATCH: case X509_V_ERR_IP_ADDRESS_MISMATCH: return CERT_NAME_MISMATCH;
        case X509_V_ERR_UNABLE_TO_GET_ISSUER_CERT: case X509_V_ERR_UNABLE_TO_GET_ISSUER_CERT_LOCALLY:
        case X509_V_ERR_UNABLE_TO_VERIFY_LEAF_SIGNATURE: case X509_V_ERR_DEPTH_ZERO_SELF_SIGNED_CERT:
        case X509_V_ERR_SELF_SIGNED_CERT_IN_CHAIN: case X509_V_ERR_CERT_UNTRUSTED: case X509_V_ERR_CERT_REJECTED:
        case X509_V_ERR_CERT_REVOKED: case X509_V_ERR_SUBJECT_ISSUER_MISMATCH: case X509_V_ERR_AKID_SKID_MISMATCH:
        case X509_V_ERR_AKID_ISSUER_SERIAL_MISMATCH: return CERT_UNKNOWN_ISSUER;
        case X509_V_ERR_CERT_SIGNATURE_FAILURE: case X509_V_ERR_UNABLE_TO_DECRYPT_CERT_SIGNATURE: return CERT_BAD_SIGNATURE;
        case X509_V_ERR_CA_MD_TOO_WEAK: return CERT_UNSUPPORTED_SIGNATURE;
        case X509_V_ERR_UNABLE_TO_DECODE_ISSUER_PUBLIC_KEY: case X509_V_ERR_EE_KEY_TOO_SMALL:
        case X509_V_ERR_CA_KEY_TOO_SMALL: case X509_V_ERR_EC_KEY_EXPLICIT_PARAMS: return CERT_UNSUPPORTED_KEY;
        case X509_V_ERR_INVALID_CA: return CERT_NOT_CA;
        case X509_V_ERR_INVALID_NON_CA: return CERT_CA_AS_LEAF;
        case X509_V_ERR_PATH_LENGTH_EXCEEDED: case X509_V_ERR_PROXY_PATH_LENGTH_EXCEEDED: return CERT_PATH_LEN_EXCEEDED;
        case X509_V_ERR_CERT_CHAIN_TOO_LONG: return CERT_CHAIN_TOO_DEEP;
        case X509_V_ERR_KEYUSAGE_NO_CERTSIGN: case X509_V_ERR_KEYUSAGE_NO_DIGITAL_SIGNATURE: return CERT_KEY_USAGE;
        case X509_V_ERR_INVALID_PURPOSE: return CERT_EXTENDED_KEY_USAGE;
        case X509_V_ERR_UNHANDLED_CRITICAL_EXTENSION: return CERT_UNKNOWN_CRITICAL_EXT;
        case X509_V_ERR_PERMITTED_VIOLATION: case X509_V_ERR_EXCLUDED_VIOLATION: case X509_V_ERR_SUBTREE_MINMAX:
        case X509_V_ERR_UNSUPPORTED_CONSTRAINT_TYPE: case X509_V_ERR_UNSUPPORTED_CONSTRAINT_SYNTAX:
        case X509_V_ERR_UNSUPPORTED_NAME_SYNTAX: case X509_V_ERR_NAME_CONSTRAINTS_WITHOUT_SANS: return CERT_NAME_CONSTRAINTS;
        default: return CERT_BAD_ENCODING;
    }
}

/* ---- What passes on the wire */

static size_t be24(const uint8_t *p) { return ((size_t)p[0] << 16) | ((size_t)p[1] << 8) | p[2]; }

/* Keep the certificates as [32-bit length][DER]..., for the inspector and for messages, and check their form. */
static void read_certs(conn *c, const uint8_t *m, size_t len, int v13) {
    size_t p = 4u;
    int n = 0;
    c->saw_certs = 1;
    c->bad_certs = 1;
    c->bad_depth = 0;
    drop(&c->certs);
    if (len < 7u || be24(m + 1u) != len - 4u) return;
    if (v13) {
        size_t context = m[p++];
        if (context > len - p) return;
        p += context;
    }
    if (len - p < 3u || be24(m + p) != len - p - 3u) return;
    p += 3u;
    int bad = p == len;
    while (p < len) {
        if (n >= (int)MAX_CERTS) { c->bad_depth = n; return; }
        if (len - p < 3u) return;
        size_t size = be24(m + p);
        p += 3u;
        if (size == 0u || size > len - p) return;
        uint8_t head[4] = { (uint8_t)(size >> 24), (uint8_t)(size >> 16), (uint8_t)(size >> 8), (uint8_t)size };
        if (!put(&c->certs, head, 4u) || !put(&c->certs, m + p, size)) return;
        if (!bad && !der_cert_ok(m + p, size)) { bad = 1; c->bad_depth = n; }
        p += size;
        if (v13) {
            if (len - p < 2u) return;
            size_t exts = ((size_t)m[p] << 8) | m[p + 1u];
            p += 2u;
            if (exts > len - p) return;
            p += exts;
        }
        n++;
    }
    c->bad_certs = bad;
}

static void on_message(int sent, int version, int type, const void *buf, size_t len, SSL *ssl, void *arg) {
    (void)version;
    (void)arg;
    conn *c = ssl != NULL ? (conn *)SSL_get_app_data(ssl) : NULL;
    if (c == NULL || sent || type != SSL3_RT_HANDSHAKE || buf == NULL || len == 0u) return;
    if (c->state == SHAKING) {
        if (((const uint8_t *)buf)[0] == SSL3_MT_CERTIFICATE) read_certs(c, buf, len, SSL_version(ssl) == TLS1_3_VERSION);
    } else if (c->idle <= MAX_IDLE) c->idle++;
}

static void on_info(const SSL *ssl, int where, int ret) {
    conn *c = ssl != NULL ? (conn *)SSL_get_app_data(ssl) : NULL;
    if (c == NULL || (where & SSL_CB_READ_ALERT) != SSL_CB_READ_ALERT) return;
    int level = (ret >> 8) & 0xff, what = ret & 0xff;
    if (level == SSL3_AL_FATAL || (what != SSL_AD_CLOSE_NOTIFY && what != SSL_AD_USER_CANCELLED)) c->alert = what;
}

static void set_words(conn *c, const char *s) {
    size_t n = 0u;
    if (s == NULL) s = "";
    while (s[n] != '\0' && n + 1u < sizeof(c->words)) {
        char ch = s[n];
        c->words[n++] = ch == '_' ? ' ' : (ch >= 'A' && ch <= 'Z') ? (char)(ch + 32) : ch;
    }
    c->words[n] = '\0';
}

static int fail(conn *c, uint32_t why, uint32_t code, uint32_t depth, const char *words) {
    if (c->state != FAILED) {
        c->state = FAILED;
        c->why = why;
        c->code = code;
        c->depth = depth;
        set_words(c, words);
    }
    return FAILED;
}

static int fail_ssl(conn *c) {
    uint32_t code, best = 0u;
    while ((code = ERR_get_error()) != 0u) {
        if (best == 0u || (ERR_GET_LIB(code) == ERR_LIB_SSL && ERR_GET_LIB(best) != ERR_LIB_SSL)) best = code;
    }
    if (c->state == SHAKING && c->saw_certs && !c->owner->insecure) {
        if (c->bad_certs) return fail(c, WHY_CERT, CERT_BAD_ENCODING, (uint32_t)c->bad_depth, "bad certificate");
        if (c->verify_err != X509_V_OK)
            return fail(c, WHY_CERT, fault_of(c->verify_err), (uint32_t)c->verify_depth, X509_verify_cert_error_string(c->verify_err));
    }
    if (c->alert >= 0) return fail(c, WHY_ALERT, (uint32_t)c->alert, 0u, SSL_alert_desc_string_long(c->alert));
    /* TLS 1.3 looks at the key usage before it asks on_verify. */
    if (c->state == SHAKING && best != 0u && ERR_GET_LIB(best) == ERR_LIB_SSL && ERR_GET_REASON(best) == SSL_R_KEY_USAGE_BIT_INCORRECT)
        return fail(c, WHY_CERT, CERT_KEY_USAGE, 0u, "key usage does not include digital signature");
    const char *words = best != 0u ? ERR_reason_error_string(best) : NULL;
    return fail(c, WHY_PROTOCOL, best != 0u ? (uint32_t)ERR_GET_REASON(best) : 0u, 0u, words != NULL ? words : "unknown error");
}

static void client_unref(client *cl) {
    if (--cl->refs > 0u) return;
    SSL_CTX_free(cl->ctx);
    sk_X509_pop_free(cl->extra, X509_free);
    free(cl->denied);
    free(cl);
}

static void conn_drop(conn *c) {
    client *owner = c->owner;
    if (c->ssl != NULL) SSL_free(c->ssl);
    drop(&c->plain);
    drop(&c->certs);
    OPENSSL_cleanse(c, sizeof(*c));
    free(c);
    client_unref(owner);
}

/* ---- What native.blood calls */

/* "AWS-LC 5.19.0". Returns its length; 0 where no library is built in. */
int32_t awstls_version(uint8_t *out, size_t cap) {
    static const char name[] = "AWS-LC " AWSLC_VERSION_NUMBER_STRING;
    if (out == NULL || cap < sizeof(name) - 1u || strcmp(AWSLC_VERSION_NUMBER_STRING, AWSTLS_WANTED) != 0) return 0;
    memcpy(out, name, sizeof(name) - 1u);
    return (int32_t)(sizeof(name) - 1u);
}

/* 0 when AWS-LC can't start. */
uint64_t awstls_client(uint32_t insecure) {
    ERR_clear_error();
    client *cl = calloc(1u, sizeof(*cl));
    if (cl == NULL) return 0u;
    cl->refs = 1u;
    cl->insecure = insecure != 0u;
    cl->extra = sk_X509_new_null();
    cl->ctx = SSL_CTX_new(TLS_client_method());
    int ok = cl->extra != NULL && cl->ctx != NULL && strcmp(AWSLC_VERSION_NUMBER_STRING, AWSTLS_WANTED) == 0 &&
        SSL_CTX_set_min_proto_version(cl->ctx, TLS1_2_VERSION) == 1 &&
        SSL_CTX_set_max_proto_version(cl->ctx, TLS1_3_VERSION) == 1 &&
        SSL_CTX_set_strict_cipher_list(cl->ctx, SUITES12) == 1 &&
        SSL_CTX_set_ciphersuites(cl->ctx, SUITES13) == 1 &&
        SSL_CTX_set1_groups_list(cl->ctx, GROUPS) == 1 &&
        SSL_CTX_set_verify_algorithm_prefs(cl->ctx, SIGNATURES, sizeof(SIGNATURES) / sizeof(SIGNATURES[0])) == 1;
    if (ok) {
        /* Every connection checks its server anew: no sessions are kept, in either version. */
        (void)SSL_CTX_set_session_cache_mode(cl->ctx, SSL_SESS_CACHE_OFF);
        (void)SSL_CTX_set_options(cl->ctx, SSL_OP_NO_TICKET);
        /* Compressed certificates aren't offered, as no algorithm is added: read_certs must see them as they are. */
        (void)SSL_CTX_clear_mode(cl->ctx, SSL_MODE_ENABLE_PARTIAL_WRITE);
        (void)SSL_CTX_set_max_cert_list(cl->ctx, MAX_CERT_LIST);
        SSL_CTX_set_verify(cl->ctx, SSL_VERIFY_PEER, NULL);
        SSL_CTX_set_verify_depth(cl->ctx, MAX_DEPTH);
        SSL_CTX_set_cert_verify_callback(cl->ctx, on_verify, NULL);
        SSL_CTX_set_msg_callback(cl->ctx, on_message);
        SSL_CTX_set_info_callback(cl->ctx, on_info);
    }
    ERR_clear_error();
    if (!ok) { client_unref(cl); return 0u; }
    return (uint64_t)(uintptr_t)cl;
}

void awstls_client_free(uint64_t h) {
    client *cl = client_of(h);
    if (cl != NULL) { client_unref(cl); ERR_clear_error(); }
}

/* Trust nothing, before the roots are read again. */
int32_t awstls_roots(uint64_t h) {
    client *cl = client_of(h);
    if (cl == NULL) return 0;
    X509_STORE *store = X509_STORE_new();
    if (store == NULL) { ERR_clear_error(); return 0; }
    SSL_CTX_set_cert_store(cl->ctx, store);
    cl->denied_len = 0u;
    return 1;
}

/* With ca_only a root must also be self-issued and allowed to sign certificates. 0 when it is left out. */
int32_t awstls_anchor(uint64_t h, const uint8_t *der, size_t len, uint32_t ca_only) {
    client *cl = client_of(h);
    if (cl == NULL) return 0;
    X509 *x = parse(der, len);
    int ok = x != NULL && X509_get_version(x) == X509_VERSION_3 && key_ok(x) && !is_denied(cl, x);
    if (ok && ca_only != 0u) ok = issuer_fault(x) == X509_V_OK && X509_NAME_cmp(X509_get_subject_name(x), X509_get_issuer_name(x)) == 0;
    if (ok) ok = X509_STORE_add_cert(SSL_CTX_get_cert_store(cl->ctx), x) == 1;
    X509_free(x);
    ERR_clear_error();
    return ok;
}

/* The system distrusts this certificate, wherever in a chain it stands. The bytes needn't be well formed. */
int32_t awstls_deny(uint64_t h, const uint8_t *der, size_t len) {
    client *cl = client_of(h);
    if (cl == NULL || der == NULL) return 0;
    if (cl->denied_len == cl->denied_cap) {
        size_t cap = cl->denied_cap == 0u ? 64u : cl->denied_cap * 2u;
        void *more = cap > SIZE_MAX / SHA256_DIGEST_LENGTH ? NULL : realloc(cl->denied, cap * SHA256_DIGEST_LENGTH);
        if (more == NULL) return 0;
        cl->denied = more;
        cl->denied_cap = cap;
    }
    SHA256(der, len, cl->denied[cl->denied_len++]);
    return 1;
}

int32_t awstls_extra(uint64_t h, const uint8_t *der, size_t len) {
    client *cl = client_of(h);
    if (cl == NULL) return 0;
    X509 *x = parse(der, len);
    ERR_clear_error();
    if (x == NULL) return 0;
    for (size_t i = 0u; i < sk_X509_num(cl->extra); i++) {
        if (X509_cmp(sk_X509_value(cl->extra, i), x) == 0) { X509_free(x); return 1; }
    }
    if (sk_X509_num(cl->extra) >= MAX_EXTRA || sk_X509_push(cl->extra, x) == 0u) { X509_free(x); return 0; }
    return 1;
}

void awstls_forget(uint64_t h) {
    client *cl = client_of(h);
    if (cl == NULL) return;
    while (sk_X509_num(cl->extra) > 0u) X509_free(sk_X509_pop(cl->extra));
}

/* kind: 0 for a DNS name, 4 and 6 for the bytes of an address. alpn: [length][name]... The ClientHello waits in
 * TAKE_WIRE. 0 when that name can't be checked. */
uint64_t awstls_open(uint64_t h, uint32_t kind, const uint8_t *name, size_t name_len, const uint8_t *alpn, size_t alpn_len, int64_t now) {
    client *cl = client_of(h);
    if (cl == NULL || name == NULL || alpn_len > 65535u || (alpn_len > 0u && alpn == NULL)) return 0u;
    ERR_clear_error();
    conn *c = calloc(1u, sizeof(*c));
    if (c == NULL) return 0u;
    c->owner = cl;
    cl->refs++;
    c->alert = -1;
    c->verify_err = X509_V_OK;
    c->ssl = SSL_new(cl->ctx);
    if (c->ssl == NULL || SSL_set_app_data(c->ssl, c) != 1) goto bad;
    SSL_set_connect_state(c->ssl);
    SSL_set_renegotiate_mode(c->ssl, ssl_renegotiate_never);
    if (!cl->insecure) SSL_set_enforce_rsa_key_usage(c->ssl, 1);

    X509_VERIFY_PARAM *param = SSL_get0_param(c->ssl);
    X509_VERIFY_PARAM_set_hostflags(param, X509_CHECK_FLAG_NEVER_CHECK_SUBJECT | X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS);
    if (kind == 0u) {
        char host[254];
        if (name_len == 0u || name_len >= sizeof(host) || memchr(name, 0, name_len) != NULL) goto bad;
        memcpy(host, name, name_len);
        host[name_len] = '\0';
        if (SSL_set_tlsext_host_name(c->ssl, host) != 1 || X509_VERIFY_PARAM_set1_host(param, host, name_len) != 1) goto bad;
    } else if ((kind == 4u && name_len == 4u) || (kind == 6u && name_len == 16u)) {
        /* RFC 6066 3: an address is never sent as a name. */
        if (X509_VERIFY_PARAM_set1_ip(param, name, name_len) != 1) goto bad;
    } else goto bad;
    X509_VERIFY_PARAM_set_time_posix(param, now);
    if (X509_VERIFY_PARAM_set_flags(param, X509_V_FLAG_USE_CHECK_TIME | X509_V_FLAG_PARTIAL_CHAIN | X509_V_FLAG_TRUSTED_FIRST) != 1) goto bad;
    if (alpn_len > 0u && SSL_set_alpn_protos(c->ssl, alpn, (unsigned)alpn_len) != 0) goto bad;

    BIO *in = BIO_new(BIO_s_mem()), *out = BIO_new(BIO_s_mem());
    if (in == NULL || out == NULL) { BIO_free(in); BIO_free(out); goto bad; }
    (void)BIO_set_mem_eof_return(in, -1);
    SSL_set_bio(c->ssl, in, out);
    c->in = in;
    c->out = out;
    int r = SSL_do_handshake(c->ssl);
    if (r != -1 || SSL_get_error(c->ssl, r) != SSL_ERROR_WANT_READ || BIO_ctrl_pending(out) == 0u) goto bad;
    ERR_clear_error();
    return (uint64_t)(uintptr_t)c;

bad:
    conn_drop(c);
    ERR_clear_error();
    return 0u;
}

static int shake(conn *c) {
    int r = SSL_do_handshake(c->ssl);
    if (r != 1) return SSL_get_error(c->ssl, r) == SSL_ERROR_WANT_READ ? SHAKING : fail_ssl(c);
    int v = SSL_version(c->ssl);
    if (v != TLS1_2_VERSION && v != TLS1_3_VERSION) return fail(c, WHY_PROTOCOL, 0u, 0u, "unsupported protocol");
    /* on_verify has run and agreed: no session is ever resumed. */
    if (!c->saw_certs || SSL_session_reused(c->ssl) || (!c->owner->insecure && (c->bad_certs || SSL_get_verify_result(c->ssl) != X509_V_OK)))
        return fail(c, WHY_CERT, CERT_BAD_ENCODING, 0u, "the certificate was not checked");
    c->state = OPEN;
    return OPEN;
}

/* Take in bytes from the socket. Afterwards take the wire and the plain bytes, also when the answer is FAILED. */
int32_t awstls_feed(uint64_t h, const uint8_t *in, size_t len) {
    conn *c = conn_of(h);
    if (c == NULL) return FAILED;
    if (c->state == FAILED || c->state == CLOSED) return c->state;
    ERR_clear_error();
    while (len > 0u) {
        int n = len > 1048576u ? 1048576 : (int)len;
        if (BIO_write(c->in, in, n) != n) { (void)fail(c, WHY_PROTOCOL, 0u, 0u, "out of memory"); goto done; }
        in += n;
        len -= (size_t)n;
    }
    if (c->state == SHAKING && shake(c) != OPEN) goto done;
    uint8_t part[16384];
    while (1) {
        int n = SSL_read(c->ssl, part, sizeof(part));
        if (c->idle > MAX_IDLE) { (void)fail(c, WHY_PROTOCOL, 0u, 0u, "too many messages without data"); break; }
        if (n > 0) {
            c->idle = 0u;
            if (!put(&c->plain, part, (size_t)n)) { (void)fail(c, WHY_PROTOCOL, 0u, 0u, "out of memory"); break; }
            continue;
        }
        int e = SSL_get_error(c->ssl, n);
        if (e == SSL_ERROR_ZERO_RETURN) c->state = CLOSED;
        else if (e != SSL_ERROR_WANT_READ) (void)fail_ssl(c);
        break;
    }
    OPENSSL_cleanse(part, sizeof(part));
    /* AWS-LC keeps the answer to a KeyUpdate until something is written. */
    if (c->state == OPEN && SSL_get_key_update_type(c->ssl) != SSL_KEY_UPDATE_NONE && SSL_write(c->ssl, NULL, 0) < 0) (void)fail_ssl(c);
done:
    ERR_clear_error();
    return c->state;
}

int32_t awstls_seal(uint64_t h, const uint8_t *in, size_t len) {
    conn *c = conn_of(h);
    if (c == NULL) return FAILED;
    ERR_clear_error();
    while (len > 0u && c->state == OPEN) {
        int n = len > MAX_SEAL ? (int)MAX_SEAL : (int)len;
        if (SSL_write(c->ssl, in, n) != n) { (void)fail_ssl(c); break; }
        in += n;
        len -= (size_t)n;
    }
    ERR_clear_error();
    return c->state;
}

/* Say goodbye: close_notify is left in TAKE_WIRE. */
int32_t awstls_bye(uint64_t h) {
    conn *c = conn_of(h);
    if (c == NULL) return FAILED;
    ERR_clear_error();
    if (c->state == OPEN) { (void)SSL_shutdown(c->ssl); c->state = CLOSED; }
    ERR_clear_error();
    return c->state;
}

void awstls_state(uint64_t h, awstls_info *out) {
    conn *c = conn_of(h);
    if (out == NULL) return;
    memset(out, 0, sizeof(*out));
    if (c == NULL) return;
    if (c->state == OPEN || c->state == CLOSED) {
        const SSL_CIPHER *s = SSL_get_current_cipher(c->ssl);
        out->version = (uint32_t)SSL_version(c->ssl);
        out->suite = s != NULL ? SSL_CIPHER_get_protocol_id(s) : 0u;
        out->group = SSL_get_group_id(c->ssl);
        out->extended = SSL_get_extms_support(c->ssl) ? 1u : 0u;
    }
    out->why = c->why;
    out->code = c->code;
    out->depth = c->depth;
    out->wire = BIO_ctrl_pending(c->out);
    out->plain = c->plain.len;
    out->certs = c->certs.len;
    const unsigned char *alpn = NULL;
    unsigned n = 0u;
    if (c->state == FAILED) n = (unsigned)strlen(c->words);
    else SSL_get0_alpn_selected(c->ssl, &alpn, &n);
    out->text = n;
}

/* Copy one of the four out, whole or not at all, and return its length. Wire and plain bytes are then gone.
 * TAKE_TEXT is the protocol the server chose or, once failed, a reason in a few words. */
uint64_t awstls_take(uint64_t h, uint32_t which, uint8_t *out, size_t cap) {
    conn *c = conn_of(h);
    if (c == NULL || out == NULL || cap == 0u) return 0u;
    size_t n = 0u;
    if (which == TAKE_WIRE) {
        n = BIO_ctrl_pending(c->out);
        if (n == 0u || n > cap || n > INT_MAX) return 0u;
        if (BIO_read(c->out, out, (int)n) != (int)n) n = 0u;
        ERR_clear_error();
    } else if (which == TAKE_PLAIN) {
        n = c->plain.len;
        if (n == 0u || n > cap) return 0u;
        memcpy(out, c->plain.at, n);
        /* A big buffer isn't kept for connections that rest. */
        if (c->plain.cap > 65536u) drop(&c->plain);
        else { OPENSSL_cleanse(c->plain.at, n); c->plain.len = 0u; }
    } else if (which == TAKE_CERTS) {
        n = c->certs.len;
        if (n == 0u || n > cap) return 0u;
        memcpy(out, c->certs.at, n);
    } else if (which == TAKE_TEXT) {
        const unsigned char *from = (const unsigned char *)c->words;
        unsigned len = 0u;
        if (c->state == FAILED) len = (unsigned)strlen(c->words);
        else SSL_get0_alpn_selected(c->ssl, &from, &len);
        n = len;
        if (n == 0u || n > cap) return 0u;
        memcpy(out, from, n);
    }
    return n;
}

void awstls_free(uint64_t h) {
    conn *c = conn_of(h);
    if (c != NULL) { conn_drop(c); ERR_clear_error(); }
}

#endif
