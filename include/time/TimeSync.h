#pragma once

#include <Arduino.h>

// SNTP clock used before certificate generation and TLS handshakes. mbedTLS
// validates notBefore/notAfter, so an unsynced device would reject its own
// freshly generated certificates.
namespace timeSync {

// Minimum acceptable epoch (2024-01-01). Anything earlier means SNTP has not
// provided a usable clock yet.
constexpr time_t MIN_VALID_EPOCH = 1704067200;

void begin();

bool synced();
bool waitForSync(unsigned long timeoutMs);

String status();

// Manual fallback for LANs without internet access.
bool setEpoch(time_t epoch);

String ntpServer();
bool setNtpServer(const String& server);

}  // namespace timeSync
