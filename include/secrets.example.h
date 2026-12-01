#pragma once

// Copy this file to include/secrets.h and fill in the real values.
// include/secrets.h is gitignored; never commit credentials or the broker CA.
// These are only defaults: a flashed device can be provisioned at runtime with
// the serial "setup" wizard, which stores WiFi/MQTT credentials and the broker
// endpoint in NVS. Values saved there take precedence over these macros.
#define WIFI_SSID "YOUR_WIFI_SSID"
#define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"

// Default broker endpoint. It can be overridden at runtime from the serial or
// web console with "mqtt <host> [port]"; the override is stored in NVS, so a
// wrong address does not require a rebuild.
// For TLS, the address used here or at runtime must match the broker
// certificate CN/SAN, not just a bare IP, unless the certificate contains an
// IP subjectAltName.
#define MQTT_HOST "mqtt.example.local"
#define MQTT_PORT "8883"
#define MQTT_USER "mqttuser"
#define MQTT_PASSWORD "YOUR_MQTT_PASSWORD"

// PEM certificate of the CA that signed the broker certificate. Keep the
// newlines in the string literal. An empty value makes the firmware fail
// closed: no plaintext downgrade is available in the default build.
#define MQTT_CA_CERT ""
// Example shape (replace with your CA certificate):
// #define MQTT_CA_CERT "-----BEGIN CERTIFICATE-----\n" \
//                      "MIID...\n" \
//                      "-----END CERTIFICATE-----\n"
