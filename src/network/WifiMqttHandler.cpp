#include "network/WifiMqttHandler.h"
#include <Arduino.h>
#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <cstring>
#include "BusTrace.h"
#include "MasterControl.h"
#include "Version.h"
#include "device/DeviceConfig.h"
#include "network/MqttServerConfig.h"
#include "secrets.h"
#include "time/TimeSync.h"

#ifndef SPLFLAP_MQTT_TLS
#define SPLFLAP_MQTT_TLS 1
#endif
#if SPLFLAP_MQTT_TLS
#include <WiFiClientSecure.h>
#endif
#ifndef MQTT_CA_CERT
#define MQTT_CA_CERT ""
#endif

namespace {

// Loaded from DeviceConfig so the provisioning wizard can change credentials
// without a rebuild. Keep them as stable String objects: WiFi.begin() and
// PubSubClient::connect() only borrow the c_str() pointers for the call.
String wifiSsid;
String wifiPassword;
String mqttUser;
String mqttPassword;
String runtimeCaPem;
const char* const MQTT_CLIENT_ID = "SplitFlapMaster";

#if SPLFLAP_MQTT_TLS
// Certificate-verified TLS. There is deliberately no setInsecure() path: a
// missing CA certificate makes the client fail closed instead of downgrading.
WiFiClientSecure wifiClient;
#else
WiFiClient wifiClient;
#endif
PubSubClient client(wifiClient);

// PubSubClient needs room for the whole fixed header, topic-length bytes,
// topic and payload. Master firmware chunks are base64-encoded in the client,
// so reserve enough for a ~16 KB chunk before loop() parses it: growing the
// buffer inside the callback would already be too late.
constexpr size_t MQTT_BUFFER_SIZE = 24576;
size_t mqttBufferSize = MQTT_BUFFER_SIZE;

constexpr unsigned long WIFI_RETRY_INTERVAL_MS = 10000;
constexpr unsigned long MQTT_RETRY_INTERVAL_MS = 5000;

unsigned long wifiRetryMs = 0;
unsigned long mqttRetryMs = 0;
bool wifiAtFullPower = false;

// The offline will is retained too, so it carries the same additive fields as
// the live Status Payload. The version comes from Version.h, never a literal.
String offlineWillPayload() {
    return String("{\"state\":\"offline\",\"modules\":[],\"modules_count\":0,")
           + "\"ip\":\"\",\"master_ota\":{\"state\":\"idle\",\"progress\":0,"
           + "\"received\":0,\"size\":0,\"version\":\"" + MASTER_VERSION
           + "\",\"target_version\":\"\",\"error\":\"\"}}";
}

// Firmware-side discovery duplicates the entities created by the Home
// Assistant integration, so it is disabled by default.
#ifndef SPLFLAP_ENABLE_MQTT_DISCOVERY
#define SPLFLAP_ENABLE_MQTT_DISCOVERY 0
#endif

constexpr char DISCOVERY_TOPIC[] =
    "homeassistant/sensor/splflp_master_status/config";
// Older firmware published a second config with the same unique_id here.
constexpr char LEGACY_DEVICE_DISCOVERY_TOPIC[] =
    "homeassistant/device/splflp_master/config";

void publishDiscovery() {
    client.publish(LEGACY_DEVICE_DISCOVERY_TOPIC, "", true);

#if SPLFLAP_ENABLE_MQTT_DISCOVERY
    JsonDocument doc;
    doc["name"] = "SplitFlap Status";
    doc["state_topic"] = masterTopics::STATUS;
    doc["unique_id"] = "splflp_master_status";
    doc["value_template"] = "{{ value_json.state }}";

    JsonObject device = doc["device"].to<JsonObject>();
    JsonArray identifiers = device["identifiers"].to<JsonArray>();
    identifiers.add("splflp_master");
    device["name"] = "SplitFlap Master";
    device["model"] = "ESP32-C3 RS485 Master";
    device["manufacturer"] = "DIY";

    char buffer[512];
    serializeJson(doc, buffer);
    client.publish(DISCOVERY_TOPIC, buffer, true);
    Serial.println("Published MQTT Discovery configuration!");
#else
    client.publish(DISCOVERY_TOPIC, "", true);
#endif
}

bool publishMqtt(const String& topic, const String& payload, bool retained) {
    const size_t needed =
        payload.length() + topic.length() + MQTT_MAX_HEADER_SIZE + 2;
    if (needed > 65535) {
        busTraceLine(BusSource::Master,
                     "Status payload is too large for MQTT, not publishing");
        return false;
    }
    if (needed > mqttBufferSize) {
        if (!client.setBufferSize(static_cast<uint16_t>(needed))) {
            busTraceLine(BusSource::Master,
                         "Failed to grow MQTT buffer, not publishing");
            return false;
        }
        mqttBufferSize = needed;
    }
    if (!client.publish(topic.c_str(), payload.c_str(), retained)) {
        busTraceLine(BusSource::Master, "MQTT publish of the status failed");
        return false;
    }
    return true;
}

// The console library advertises its mDNS hostname from setup(), which runs
// before the station has an address. mDNS then runs with 0.0.0.0, so the name
// is published without an A record and <host>.local never resolves. Publish it
// again here once there is an address, and again if DHCP hands out a new one.
#ifndef WEBSERIAL_MDNS_HOSTNAME
#define WEBSERIAL_MDNS_HOSTNAME "splitflap"
#endif
#ifndef WEBSERIAL_HTTP_PORT
#define WEBSERIAL_HTTP_PORT 80
#endif
constexpr unsigned long MDNS_RETRY_INTERVAL_MS = 10000;
IPAddress mdnsIp;
unsigned long mdnsRetryMs = 0;

void ensureMdns() {
    if (WiFi.status() != WL_CONNECTED) return;
    const IPAddress ip = WiFi.localIP();
    if (mdnsIp == ip) return;

    const unsigned long now = millis();
    if (mdnsRetryMs != 0 && now - mdnsRetryMs < MDNS_RETRY_INTERVAL_MS) {
        return;
    }
    mdnsRetryMs = now == 0 ? 1 : now;

    // Restart the responder so the address is registered with it; a second
    // MDNS.begin() without end() fails with "already initialized".
    MDNS.end();
    if (!MDNS.begin(WEBSERIAL_MDNS_HOSTNAME)) return;
    MDNS.addService("http", "tcp", WEBSERIAL_HTTP_PORT);
    mdnsIp = ip;
    mdnsRetryMs = 0;
    Serial.print("[WIFI] mDNS: http://");
    Serial.print(WEBSERIAL_MDNS_HOSTNAME);
    Serial.print(".local (");
    Serial.print(ip);
    Serial.println(")");
}

// Start WiFi without waiting. handleMqtt() retries in the background so a
// router that boots after the display is picked up without a reboot.
void beginWifiImpl() {
    Serial.println("Connecting to WiFi...");
    WiFi.setSleep(false);
    WiFi.mode(WIFI_STA);
    WiFi.setTxPower(WIFI_POWER_8_5dBm);
    WiFi.begin(wifiSsid.c_str(), wifiPassword.c_str());
}

bool ensureWifi() {
    if (WiFi.status() == WL_CONNECTED) {
        wifiRetryMs = 0;
        if (!wifiAtFullPower) {
            wifiAtFullPower = true;
            WiFi.setTxPower(WIFI_POWER_8_5dBm);
            Serial.print("WiFi connected! IP address: ");
            Serial.println(WiFi.localIP());
            // Additive status field: diagnostic address only (no network OTA).
            masterControl.setLocalIp(WiFi.localIP().toString());
            masterControl.publishStatus();
            // SNTP needs a netif and DNS, so it is (re)started here rather
            // than at boot. Doing it on every association also recovers from
            // a router that was down at first boot.
            timeSync::start();
        }
        ensureMdns();
        return true;
    }

    wifiAtFullPower = false;
    const unsigned long now = millis();
    if (wifiRetryMs != 0 && now - wifiRetryMs < WIFI_RETRY_INTERVAL_MS) {
        return false;
    }
    wifiRetryMs = now == 0 ? 1 : now;
    Serial.println("WiFi connection lost, restarting association attempt");
    WiFi.disconnect();
    WiFi.begin(wifiSsid.c_str(), wifiPassword.c_str());
    return false;
}

bool ensureMqtt() {
    if (client.connected()) {
        mqttRetryMs = 0;
        return true;
    }

#if SPLFLAP_MQTT_TLS
    // mbedTLS checks certificate validity dates. Without a usable clock even a
    // freshly signed certificate looks "not yet valid" and fails as rc=-2.
    static unsigned long clockLogMs = 0;
    if (!timeSync::synced()) {
        if (clockLogMs == 0 || millis() - clockLogMs >= 30000UL) {
            Serial.println("[TLS] waiting for NTP before connecting");
            clockLogMs = millis();
        }
        return false;
    }
#endif

    const unsigned long now = millis();
    if (mqttRetryMs != 0 && now - mqttRetryMs < MQTT_RETRY_INTERVAL_MS) {
        return false;
    }
    mqttRetryMs = now == 0 ? 1 : now;

    Serial.printf("Attempting MQTT connection to %s:%u...",
                  mqttServerConfig::host(), mqttServerConfig::port());
    const String offlineWill = offlineWillPayload();
    if (!client.connect(MQTT_CLIENT_ID, mqttUser.c_str(), mqttPassword.c_str(),
                        masterTopics::STATUS, 1, true,
                        offlineWill.c_str())) {
        Serial.printf("failed, rc=%d", client.state());
#if SPLFLAP_MQTT_TLS
        // A bare rc=-2 covers both a refused socket and a TLS setup error.
        // With no CA the core refuses to open the socket at all, so call that
        // out instead of leaving the operator to guess.
        if (runtimeCaPem.length() == 0) {
            Serial.print(" (no CA certificate; TLS never starts)");
        } else {
            char tlsError[96] = {0};
            const int tlsCode = wifiClient.lastError(tlsError, sizeof(tlsError));
            Serial.printf(" tls=%d (%s)", tlsCode, tlsError);
        }
#endif
        Serial.printf(" retrying in %lus\n", MQTT_RETRY_INTERVAL_MS / 1000UL);
        return false;
    }
    Serial.println("connected!");

    client.subscribe(masterTopics::DISPLAY_TOPIC);
    client.subscribe(masterTopics::SYNC_TOPIC);
    client.subscribe(masterTopics::SCAN_TOPIC);
    client.subscribe(masterTopics::UPDATE_TOPIC);
    client.subscribe(masterTopics::CALIBRATE_TOPIC);
    client.subscribe(masterTopics::FIRMWARE_TOPIC);
    client.subscribe(masterTopics::MASTER_FIRMWARE_TOPIC);

    publishDiscovery();
    masterControl.publishStatus();
    return true;
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
    String message;
    message.reserve(length);
    for (unsigned int i = 0; i < length; i++) message += (char)payload[i];

    // Tag the whole request as HA-originated on the web console, then hand
    // interpretation to the deep control module.
    busTraceLine(BusSource::Ha, formatCommandTrace(String(topic), message));
    masterControl.beginCommand();
    masterControl.onCommand(String(topic), message);
}

}  // namespace

#if SPLFLAP_MQTT_TLS
void applyCaCert() {
    runtimeCaPem = deviceConfig::hasCaCert() ? deviceConfig::caCertPem()
                                            : String(MQTT_CA_CERT);
    if (runtimeCaPem.length() == 0) {
        Serial.println(
            "MQTT TLS is enabled but no CA is available; paste the add-on CA "
            "with 'ca set'");
    } else {
        wifiClient.setCACert(runtimeCaPem.c_str());
    }
}
#endif

void reloadDeviceConfig() {
    wifiSsid = deviceConfig::wifiSsid();
    wifiPassword = deviceConfig::wifiPassword();
    mqttUser = deviceConfig::mqttUser();
    mqttPassword = deviceConfig::mqttPassword();
#if SPLFLAP_MQTT_TLS
    applyCaCert();
#endif

    // Reassociate with the new settings and drop any session authenticated
    // with the old credentials. Both transports retry from their loop()s.
    WiFi.disconnect();
    beginWifiImpl();
    if (client.connected()) client.disconnect();
    mqttRetryMs = 0;
}

void applyMqttTlsConfig() {
#if SPLFLAP_MQTT_TLS
    applyCaCert();
    if (client.connected()) client.disconnect();
    mqttRetryMs = 0;
#endif
}

void beginWifi() {
    wifiSsid = deviceConfig::wifiSsid();
    wifiPassword = deviceConfig::wifiPassword();
    beginWifiImpl();
}

void setupMqtt() {
    mqttUser = deviceConfig::mqttUser();
    mqttPassword = deviceConfig::mqttPassword();
#if SPLFLAP_MQTT_TLS
    applyCaCert();
    Serial.println("MQTT transport: certificate-verified TLS");
#else
    Serial.println("MQTT transport: plaintext (SPLFLAP_MQTT_TLS=0)");
#endif
    mqttServerConfig::begin();
    client.setBufferSize(static_cast<uint16_t>(mqttBufferSize));
    client.setServer(mqttServerConfig::host(), mqttServerConfig::port());
    client.setCallback(mqttCallback);

    masterControl.setPublisher(publishMqtt);
    masterControl.setPump([]() { client.loop(); });
    masterControl.begin();

    // Command handling stays inside the callback, but status publishes are
    // deferred until client.loop() returns (MasterControl::beginCommand/endCommand).
    Serial.println("setUp Mqtt");
}

bool setMqttServer(const String& host, uint16_t port) {
    if (!mqttServerConfig::set(host, port)) return false;
    if (client.connected()) client.disconnect();
    client.setServer(mqttServerConfig::host(), mqttServerConfig::port());
    mqttRetryMs = 0;
    return true;
}

void resetMqttServer() {
    mqttServerConfig::clear();
    if (client.connected()) client.disconnect();
    client.setServer(mqttServerConfig::host(), mqttServerConfig::port());
    mqttRetryMs = 0;
}

void handleMqtt() {
    if (!ensureWifi()) return;
    if (!ensureMqtt()) return;

    client.loop();
    // Publish after the callback has returned to PubSubClient. A pending flag
    // survives a dropped connection and is flushed on the next loop pass.
    masterControl.endCommand();
    if (!client.connected()) return;

    // Commands are served by the callback. Time-driven work (scan slices,
    // settled-move readback and heartbeat) lives in MasterControl.
    masterControl.tick();
}
