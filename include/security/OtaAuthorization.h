#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <cstdint>

// The device side of paired master OTA. The authorizer owns the pairing key,
// the per-boot challenge and the anti-rollback floor. It is an interface so
// host tests can inject a fake without pulling NVS or ESP-IDF into them.
class OtaAuthorizer {
  public:
    virtual ~OtaAuthorizer() = default;

    // Check an incoming `begin` command before any OTA slot is reserved.
    // Returns false and fills `error` when the command is not authorized.
    virtual bool authorizeBegin(JsonObject command, String& error) = 0;
    // Called after a verified image commits, to prevent flashing an older one.
    virtual void recordAcceptedVersion(const char* version) = 0;

    virtual const char* challenge() const = 0;
    virtual bool paired() const = 0;
};

// Canonical bytes covered by the `auth` HMAC. Field order and the domain
// separator are fixed: JSON key order and formatting must never matter.
//   sf-master-ota-v3 \n challenge \n version \n size \n sha256
inline String masterOtaAuthMessage(const String& challenge,
                                   const String& version,
                                   uint32_t size,
                                   const String& sha256) {
    String message("sf-master-ota-v3\n");
    message += challenge;
    message += "\n";
    message += version;
    message += "\n";
    message += String(size);
    message += "\n";
    message += sha256;
    return message;
}

// Parse the "<bus>.<mqtt>.<release.release>" form used by Version.h.
bool parseMasterVersion(const String& text, uint32_t parts[4]);

// -1 when a is older than b (or invalid), 0 equal, 1 newer.
int compareMasterVersions(const String& a, const String& b);
