#include "security/HmacSha256.h"

#include <cstring>

#include "ota/Sha256.h"

namespace sf {

namespace {

constexpr size_t SHA256_BLOCK = 64;
constexpr char HEX[] = "0123456789abcdef";

}  // namespace

void hmacSha256(const uint8_t* key, size_t keyLen,
                const uint8_t* data, size_t dataLen, uint8_t out[32]) {
    uint8_t block[SHA256_BLOCK] = {};
    if (keyLen > SHA256_BLOCK) {
        Sha256 keyHash;
        keyHash.update(key, keyLen);
        keyHash.digest(block);
    } else if (keyLen > 0) {
        memcpy(block, key, keyLen);
    }

    uint8_t inner[SHA256_BLOCK];
    uint8_t outer[SHA256_BLOCK];
    for (size_t i = 0; i < SHA256_BLOCK; i++) {
        inner[i] = (uint8_t)(block[i] ^ 0x36);
        outer[i] = (uint8_t)(block[i] ^ 0x5c);
    }

    uint8_t innerDigest[32];
    Sha256 innerHash;
    innerHash.update(inner, sizeof(inner));
    innerHash.update(data, dataLen);
    innerHash.digest(innerDigest);

    Sha256 outerHash;
    outerHash.update(outer, sizeof(outer));
    outerHash.update(innerDigest, sizeof(innerDigest));
    outerHash.digest(out);
}

void bytesToHex(const uint8_t* bytes, size_t len, char* out) {
    for (size_t i = 0; i < len; i++) {
        out[2 * i] = HEX[bytes[i] >> 4];
        out[2 * i + 1] = HEX[bytes[i] & 0x0F];
    }
    out[2 * len] = '\0';
}

void hmacSha256Hex(const uint8_t* key, size_t keyLen,
                   const uint8_t* data, size_t dataLen, char out[65]) {
    uint8_t digest[32];
    hmacSha256(key, keyLen, data, dataLen, digest);
    bytesToHex(digest, sizeof(digest), out);
}

bool hexStringEquals(const char* expected, const char* actual, size_t len) {
    if (expected == nullptr || actual == nullptr) return false;
    if (strlen(expected) != len || strlen(actual) != len) return false;

    volatile uint8_t diff = 0;
    for (size_t i = 0; i < len; i++) {
        diff |= (uint8_t)(expected[i] ^ actual[i]);
    }
    return diff == 0;
}

}  // namespace sf
