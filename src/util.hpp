#pragma once
#include <string>
#include <ctime>
#include <openssl/rand.h>
#include <openssl/evp.h>

namespace util {

// Hex-encode raw bytes.
inline std::string to_hex(const unsigned char* data, size_t len) {
    static const char* k = "0123456789abcdef";
    std::string out;
    out.reserve(len * 2);
    for (size_t i = 0; i < len; ++i) {
        out.push_back(k[data[i] >> 4]);
        out.push_back(k[data[i] & 0xf]);
    }
    return out;
}

// Cryptographically-random hex string of `nbytes` bytes (2*nbytes chars).
inline std::string random_hex(size_t nbytes) {
    unsigned char buf[64];
    if (nbytes > sizeof(buf)) nbytes = sizeof(buf);
    RAND_bytes(buf, (int)nbytes);
    return to_hex(buf, nbytes);
}

// SHA-256(salt + password) as hex, using the non-deprecated EVP API.
inline std::string sha256_hex(const std::string& salt, const std::string& msg) {
    unsigned char out[EVP_MAX_MD_SIZE];
    unsigned int out_len = 0;
    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr);
    EVP_DigestUpdate(ctx, salt.data(), salt.size());
    EVP_DigestUpdate(ctx, msg.data(), msg.size());
    EVP_DigestFinal_ex(ctx, out, &out_len);
    EVP_MD_CTX_free(ctx);
    return to_hex(out, out_len);
}

// Constant-time string compare to avoid timing leaks on the password hash.
inline bool secure_equal(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (size_t i = 0; i < a.size(); ++i) diff |= (unsigned char)(a[i] ^ b[i]);
    return diff == 0;
}

// Whole days since the Unix epoch (UTC). Used for streak bookkeeping.
inline long today_day() { return (long)(time(nullptr) / 86400); }

inline long now_ts() { return (long)time(nullptr); }

} // namespace util
