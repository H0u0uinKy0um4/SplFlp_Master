#pragma once

#include <Arduino.h>

// WiFi/MQTT transport adapter. Protocol decisions live in MasterControl.
void beginWifi();
void setupMqtt();
void handleMqtt();

// Persist and apply a new broker endpoint (IPv4 address or DNS/mDNS name).
// Returns false when the host or port is invalid, leaving the old endpoint.
bool setMqttServer(const String& host, uint16_t port);
void resetMqttServer();

// Reload WiFi and MQTT credentials from DeviceConfig after provisioning and
// reconnect with them.
void reloadDeviceConfig();

// Apply a newly stored or removed CA to the TLS client without dropping WiFi.
// MQTT is disconnected so it reconnects with the new trust anchor.
void applyMqttTlsConfig();
