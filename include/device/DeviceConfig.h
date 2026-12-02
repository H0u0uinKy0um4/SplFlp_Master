#pragma once

#include <Arduino.h>

// Runtime device settings stored in NVS. WiFi and MQTT credentials used to be
// compile-time constants in secrets.h; the serial setup wizard writes these
// values instead so one prebuilt image can be provisioned in the field.
// secrets.h remains the fallback for developer builds.
namespace deviceConfig {

constexpr size_t MAX_WIFI_SSID_LENGTH = 32;
constexpr size_t MAX_WIFI_PASSWORD_LENGTH = 63;
constexpr size_t MAX_MQTT_USER_LENGTH = 64;
constexpr size_t MAX_MQTT_PASSWORD_LENGTH = 64;
constexpr size_t MAX_CA_CERT_LENGTH = 2048;
constexpr size_t MAX_FINGERPRINT_LENGTH = 72;

// Loads stored values, falling back to secrets.h for fields that were never
// provisioned. Call once before WiFi or MQTT starts.
void begin();

const String& wifiSsid();
const String& wifiPassword();
const String& mqttUser();
const String& mqttPassword();

// Public CA certificate copied from the HAOS add-on. The broker certificate is
// signed by that CA; the device never holds the CA private key.
const String& caCertPem();
const String& caFingerprint();
bool hasCaCert();

bool isValidWifiSsid(const String& ssid);
bool isValidWifiPassword(const String& password);
bool isValidMqttUser(const String& user);
bool isValidMqttPassword(const String& password);

// Persist settings. Empty WiFi/MQTT passwords and an empty MQTT user are
// valid, so callers can configure an open network or anonymous MQTT.
bool setWifi(const String& ssid, const String& password);
bool setMqttCredentials(const String& user, const String& password);
bool setCaCert(const String& pem, const String& fingerprint);

void clearWifi();
void clearMqttCredentials();
void clearCaCert();

// True when the value came from NVS rather than secrets.h.
bool hasWifiOverride();
bool hasMqttCredentialsOverride();

}  // namespace deviceConfig
