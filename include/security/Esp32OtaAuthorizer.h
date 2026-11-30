#pragma once

#include <Arduino.h>
#include <Preferences.h>

#include "security/OtaAuthorization.h"

// Device-side authorizer backed by NVS. The pairing key is generated on the
// first boot and printed only on the hardware USB serial port — never on MQTT
// and never through the (removed) web console.
class Esp32OtaAuthorizer final : public OtaAuthorizer {
  public:
    void begin();
    // Generate a new key and print it on hardware serial. Keeps the anti-
    // rollback floor, so rotating the key cannot be used to flash an older app.
    void rotate();

    bool authorizeBegin(JsonObject command, String& error) override;
    void recordAcceptedVersion(const char* version) override;
    const char* challenge() const override { return challenge_; }
    bool paired() const override { return paired_; }

  private:
    void generateKey();
    void generateChallenge();
    void printSecret();
    bool isHex(const String& text, int length) const;

    Preferences prefs_;
    uint8_t key_[32] = {};
    char challenge_[33] = "";
    bool paired_ = false;
    String minVersion_;
};

extern Esp32OtaAuthorizer esp32OtaAuthorizer;
