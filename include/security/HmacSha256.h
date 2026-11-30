#pragma once

#include <cstddef>
#include <cstdint>

namespace sf {

// HMAC-SHA256 built on the dependency-free Sha256 implementation, so the same
// authorization code compiles on the ESP32 and in the host tests.
void hmacSha256(const uint8_t* key, size_t keyLen,
                const uint8_t* data, size_t dataLen, uint8_t out[32]);

// Lowercase hex helpers for values carried in MQTT JSON.
void bytesToHex(const uint8_t* bytes, size_t len, char* out);
void hmacSha256Hex(const uint8_t* key, size_t keyLen,
                   const uint8_t* data, size_t dataLen, char out[65]);

// Constant-time comparison of two lowercase hex strings of equal length.
bool hexStringEquals(const char* expected, const char* actual, size_t len);

// Constant-time comparison of two 64-character lowercase hex strings.
inline bool hexDigestEquals(const char* expected, const char* actual) {
    return hexStringEquals(expected, actual, 64);
}

}  // namespace sf
