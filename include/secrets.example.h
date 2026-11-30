#pragma once

// Copy this file to include/secrets.h and fill in the real values.
// include/secrets.h is gitignored; never commit credentials or the broker CA.
#define WIFI_SSID "YOUR_WIFI_SSID"
#define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"

// For TLS, MQTT_HOST must match the broker certificate CN/SAN, not just an IP
// address, unless the certificate contains an IP subjectAltName.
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
