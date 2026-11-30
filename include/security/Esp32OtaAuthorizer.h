#pragma once

#include <Arduino.h>
#include <Preferences.h>

#include "security/OtaAuthorization.h"

// Device-side authorizer backed by NVS. The pairing key is generated on the
// first boot and printed through WebSerial: hardware USB serial plus the
// browser console, which is deliberately treated as an unauthenticated
// trusted-LAN debug tool.
class Esp32OtaAuthorizer final : public OtaAuthorizer {
  public:
    void begin();
    // Generate a new key and print it on hardware serial plus the web console.
    // Keeps the anti-rollback floor, so rotating the key cannot be used to
    // flash an older app.
    void rotate();
    // Print the current key on hardware serial plus the web console.
    void printSecret();

    bool authorizeBegin(JsonObject command, String& error) override;
    void recordAcceptedVersion(const char* version) override;
    const char* challenge() const override { return challenge_; }
    bool paired() const override { return paired_; }

  private:
    void generateKey();
    void generateChallenge();
    bool isHex(const String& text, int length) const;

    Preferences prefs_;
    uint8_t key_[32] = {};
    char challenge_[33] = "";
    bool paired_ = false;
    String minVersion_;
};

extern Esp32OtaAuthorizer esp32OtaAuthorizer;
