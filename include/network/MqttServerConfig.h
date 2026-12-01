#pragma once

#include <Arduino.h>

// Runtime-selectable MQTT broker endpoint, persisted in NVS. It starts from
// MQTT_HOST/MQTT_PORT in secrets.h and can be overridden from the serial or
// web console, so one firmware image works with any Home Assistant host
// instead of baking that machine's address into the build.
namespace mqttServerConfig {

// Loads the persisted endpoint (if any) and the secrets.h defaults.
void begin();

// The returned host buffer is owned by this module and stays valid for the
// lifetime of the program. PubSubClient stores the pointer it is given, so it
// must never be handed a temporary String.
const char* host();
uint16_t port();
bool isOverridden();

// Accepts an IPv4 address or a DNS/mDNS hostname. Exposed so interactive
// setup can validate all fields before writing any of them to NVS.
bool isValidHost(const String& host);

// Validates and persists a new endpoint. Returns false and leaves the current
// endpoint unchanged when the host or port is unusable.
bool set(const String& host, uint16_t port);

// Removes the persisted override and falls back to secrets.h.
void clear();

}  // namespace mqttServerConfig
