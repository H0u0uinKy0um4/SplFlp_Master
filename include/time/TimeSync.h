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

// Start or restart SNTP. Call after WiFi has an address; starting SNTP before
// association can leave the first request without a usable DNS/netif.
void start();

// Persist the clock occasionally so a reboot without NTP does not regress to
// the unsynced gate. NTP remains preferred while it is available.
void loop();

bool synced();
bool waitForSync(unsigned long timeoutMs);

String status();

// Manual fallback for LANs without internet access. The value is persisted so
// TLS can bootstrap after a reboot without NTP.
bool setEpoch(time_t epoch);

String ntpServer();
bool setNtpServer(const String& server);

// Diagnostic for the SNTP path: resolves the configured server and performs a
// single UDP/123 exchange. It prints its findings directly (DNS failure, an
// unreachable server, the server's epoch) so an operator can tell a blocked
// port apart from a firmware problem. Blocks for up to 3 s.
void probe();

}  // namespace timeSync
