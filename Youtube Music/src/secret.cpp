// SPDX-License-Identifier: GPL-3.0-or-later
#include "secret.h"
#include <cstring>

#ifdef VI_YTM_HOST // the PC build has no OpenSSL: Windows does the same calculation, the format is identical
#include <windows.h>
#include <bcrypt.h>
#include <cstdlib>
bool random_bytes(void *out, size_t n) { return BCryptGenRandom(nullptr, (PUCHAR)out, (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0; }
static bool console_id(unsigned char id[16]) { const char *t = getenv("YTM_CONSOLE_ID"); if (t && !*t) return false; memset(id, 7, 16); if (t) strncpy((char *)id, t, 16); return true; }
static bool sha256(const void *p, size_t n, unsigned char out[32]) { return BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, (PUCHAR)p, (ULONG)n, out, 32) == 0; }
static bool gcm(bool seal, const unsigned char key[32], const unsigned char iv[12], const std::string &in, std::string &out, unsigned char tag[16]) {
    BCRYPT_KEY_HANDLE k = nullptr;
    if (BCryptGenerateSymmetricKey(BCRYPT_AES_GCM_ALG_HANDLE, &k, nullptr, 0, (PUCHAR)key, 32, 0)) return false;
    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO a;
    BCRYPT_INIT_AUTH_MODE_INFO(a);
    a.pbNonce = (PUCHAR)iv; a.cbNonce = 12; a.pbTag = tag; a.cbTag = 16;
    out.resize(in.size());
    ULONG n = 0;
    const NTSTATUS rc = (seal ? BCryptEncrypt : BCryptDecrypt)(k, (PUCHAR)in.data(), (ULONG)in.size(), &a, nullptr, 0, (PUCHAR)out.data(), (ULONG)out.size(), &n, 0);
    BCryptDestroyKey(k);
    return rc == 0 && n == in.size();
}
#else
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <ps5/kernel.h>
#include <unistd.h>
bool random_bytes(void *out, size_t n) { return RAND_bytes((unsigned char *)out, (int)n) == 1; }
static bool console_id(unsigned char id[16]) { // looked up at run time, so the app starts even where it is missing
    uint32_t lib = 0;
    int (*get)(void *) = nullptr;
    for (const char *name : {"libkernel_sys.sprx", "libkernel.sprx", "libkernel_web.sprx"})
        if (!get && !kernel_dynlib_handle(getpid(), name, &lib) && lib) get = (int (*)(void *))kernel_dynlib_dlsym(getpid(), lib, "sceKernelGetOpenPsIdForSystem");
    memset(id, 0, 16);
    if (!get || get(id)) return false;
    for (int i = 0; i < 16; i++) if (id[i]) return true;
    return false;
}
static bool sha256(const void *p, size_t n, unsigned char out[32]) { return EVP_Digest(p, n, out, nullptr, EVP_sha256(), nullptr) == 1; }
static bool gcm(bool seal, const unsigned char key[32], const unsigned char iv[12], const std::string &in, std::string &out, unsigned char tag[16]) {
    EVP_CIPHER_CTX *c = EVP_CIPHER_CTX_new();
    if (!c) return false;
    int n = 0, end = 0;
    out.resize(in.size() + 16);
    bool ok = EVP_CipherInit_ex(c, EVP_aes_256_gcm(), nullptr, key, iv, seal) == 1 && EVP_CipherUpdate(c, (unsigned char *)out.data(), &n, (const unsigned char *)in.data(), (int)in.size()) == 1;
    if (ok && !seal) ok = EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_SET_TAG, 16, tag) == 1;
    ok = ok && EVP_CipherFinal_ex(c, (unsigned char *)out.data() + n, &end) == 1;
    if (ok && seal) ok = EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_GET_TAG, 16, tag) == 1;
    EVP_CIPHER_CTX_free(c);
    out.resize(ok ? size_t(n + end) : 0);
    return ok;
}
#endif

static const char kHead[] = "{\"v\":2,\"sealed\":\"", kTail[] = "\"}";
static bool console_key(unsigned char key[32]) {
    static const char what[] = "YT Music sign-in 1";
    unsigned char text[sizeof what + 16];
    memcpy(text, what, sizeof what);
    return console_id(text + sizeof what) && sha256(text, sizeof text, key);
}
bool secret_is_sealed(const std::string &t) { return t.rfind(kHead, 0) == 0; }
std::string secret_seal(const std::string &plain) {
    unsigned char key[32], iv[12], tag[16];
    std::string body, back;
    if (!console_key(key) || !random_bytes(iv, sizeof iv) || !gcm(true, key, iv, plain, body, tag)) return {};
    body = std::string((char *)iv, 12) + std::string((char *)tag, 16) + body;
    std::string out = kHead;
    for (unsigned char c : body) { out += "0123456789abcdef"[c >> 4]; out += "0123456789abcdef"[c & 15]; }
    out += kTail;
    return secret_open(out, &back) && back == plain ? out : std::string(); // never replace a sign-in with something unreadable
}
bool secret_open(const std::string &sealed, std::string *plain) {
    const size_t head = sizeof kHead - 1, tail = sizeof kTail - 1;
    if (!secret_is_sealed(sealed) || sealed.size() < head + tail + 56 || (sealed.size() - head - tail) % 2) return false;
    auto digit = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; };
    std::string body;
    for (size_t i = head; i + tail < sealed.size(); i += 2) {
        const int a = digit(sealed[i]), b = digit(sealed[i + 1]);
        if (a < 0 || b < 0) return false;
        body += char(a << 4 | b);
    }
    unsigned char key[32], iv[12], tag[16];
    memcpy(iv, body.data(), 12);
    memcpy(tag, body.data() + 12, 16);
    return console_key(key) && gcm(false, key, iv, body.substr(28), *plain, tag);
}
