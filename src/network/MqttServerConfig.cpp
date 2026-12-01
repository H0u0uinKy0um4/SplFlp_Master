#include "network/MqttServerConfig.h"

#include <Preferences.h>
#include <cstdlib>
#include <cstring>
#include "secrets.h"

namespace {

constexpr char PREF_NAMESPACE[] = "splitflap";
constexpr char KEY_HOST[] = "brokerHost";
constexpr char KEY_PORT[] = "brokerPort";
constexpr size_t MAX_HOST_LENGTH = 63;

Preferences prefs;

// PubSubClient keeps this pointer, so the storage must outlive setupMqtt() and
// every runtime change.
char currentHost[MAX_HOST_LENGTH + 1] = {};
uint16_t currentPort = 0;
bool overridden = false;

// Accept an IPv4 address or a DNS/mDNS hostname. Deliberately no colon: the
// console uses it as the host/port separator, and the ESP32 resolves the
// broker by name only after the port has been stripped.
bool validHost(const String& host) {
    const int length = host.length();
    if (length == 0 || length > static_cast<int>(MAX_HOST_LENGTH)) return false;
    for (int i = 0; i < length; i++) {
        const char c = host[i];
        const bool alpha = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
        const bool digit = c >= '0' && c <= '9';
        if (!alpha && !digit && c != '.' && c != '-' && c != '_') return false;
    }
    return true;
}

uint16_t defaultPort() {
    const int configured = atoi(MQTT_PORT);
    return configured > 0 && configured <= 65535
               ? static_cast<uint16_t>(configured)
               : static_cast<uint16_t>(8883);
}

void useDefault() {
    std::strncpy(currentHost, MQTT_HOST, MAX_HOST_LENGTH);
    currentHost[MAX_HOST_LENGTH] = '\0';
    currentPort = defaultPort();
}

}  // namespace

namespace mqttServerConfig {

void begin() {
    useDefault();
    overridden = false;

    prefs.begin(PREF_NAMESPACE, false);
    const String storedHost = prefs.getString(KEY_HOST, "");
    const uint16_t storedPort = prefs.getUShort(KEY_PORT, 0);
    if (!validHost(storedHost) || storedPort == 0) return;

    std::strncpy(currentHost, storedHost.c_str(), MAX_HOST_LENGTH);
    currentHost[MAX_HOST_LENGTH] = '\0';
    currentPort = storedPort;
    overridden = true;
}

const char* host() {
    return currentHost;
}

uint16_t port() {
    return currentPort;
}

bool isOverridden() {
    return overridden;
}

bool isValidHost(const String& host) {
    return validHost(host);
}

bool set(const String& host, uint16_t port) {
    if (!validHost(host) || port == 0) return false;

    std::strncpy(currentHost, host.c_str(), MAX_HOST_LENGTH);
    currentHost[MAX_HOST_LENGTH] = '\0';
    currentPort = port;
    overridden = true;

    prefs.putString(KEY_HOST, currentHost);
    prefs.putUShort(KEY_PORT, currentPort);
    return true;
}

void clear() {
    prefs.remove(KEY_HOST);
    prefs.remove(KEY_PORT);
    useDefault();
    overridden = false;
}

}  // namespace mqttServerConfig
