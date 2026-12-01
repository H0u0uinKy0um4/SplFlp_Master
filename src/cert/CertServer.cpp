#include "cert/CertServer.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <WebServer.h>
#include <WiFi.h>

#include <vector>

#include "cert/CertAuthority.h"
#include "network/WifiMqttHandler.h"
#include "time/TimeSync.h"

namespace certServer {
void stop();
}  // namespace certServer

namespace {

constexpr uint16_t CERT_SERVER_PORT = 81;
constexpr unsigned long SIGN_WINDOW_MS = 10UL * 60UL * 1000UL;

WebServer server(CERT_SERVER_PORT);
bool active = false;
unsigned long deadlineMs = 0;
String currentToken;

void sendJson(int code, const String& body) {
    server.send(code, "application/json", body);
}

void sendError(int code, const String& message) {
    JsonDocument doc;
    doc["api"] = 1;
    doc["error"] = message;
    String body;
    serializeJson(doc, body);
    sendJson(code, body);
}

void handleSign() {
    if (!active) {
        sendError(503, "signing window is closed");
        return;
    }
    if (millis() >= deadlineMs) {
        sendError(403, "token expired; run 'cert serve' again");
        certServer::stop();
        return;
    }

    const String provided = server.arg("token");
    if (provided.length() == 0 || !provided.equalsIgnoreCase(currentToken)) {
        sendError(403, "invalid token");
        return;
    }

    const String body = server.arg("plain");
    JsonDocument doc;
    const DeserializationError parseError = deserializeJson(doc, body);
    if (parseError) {
        sendError(400, "invalid JSON body");
        return;
    }

    const String csr = doc["csr"] | "";
    if (csr.length() == 0 || csr.indexOf("BEGIN CERTIFICATE REQUEST") < 0) {
        sendError(400, "missing certificate signing request");
        return;
    }

    std::vector<certAuthority::Host> hosts;
    JsonArray requested = doc["hosts"].as<JsonArray>();
    if (requested.isNull() || requested.size() == 0) {
        sendError(400, "missing hosts array");
        return;
    }
    for (JsonVariant value : requested) {
        const String name = value.as<String>();
        certAuthority::Host host;
        if (!certAuthority::parseHost(name, host)) {
            sendError(400, "invalid SAN host: " + name);
            return;
        }
        hosts.push_back(host);
    }

    String error;
    if (!certAuthority::ensureCaKey(error)) {
        sendError(503, error);
        return;
    }

    String certPem;
    String fingerprint;
    if (!certAuthority::sign(csr, hosts, certPem, fingerprint, error)) {
        sendError(400, error);
        return;
    }

    JsonDocument response;
    response["api"] = 1;
    response["cert"] = certPem;
    response["ca"] = certAuthority::caCertPem();
    response["fingerprint"] = fingerprint;
    String payload;
    serializeJson(response, payload);
    sendJson(200, payload);

    // One successful signing consumes the token and destroys the CA key. The
    // CA certificate stays on the device so TLS can verify the broker.
    certAuthority::wipeCaKey();
    applyMqttTlsConfig();
    certServer::stop();
    Serial.println("[CERT] broker certificate signed; CA key wiped");
}

}  // namespace

namespace certServer {

void begin() {
    server.on("/cert/sign", HTTP_POST, handleSign);
    server.onNotFound([]() { sendError(404, "not found"); });
}

bool start() {
    if (active) {
        Serial.println("[CERT] signing window is already open");
        return true;
    }
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("[CERT] WiFi is not connected; cannot serve certificates");
        return false;
    }
    if (!timeSync::synced()) {
        Serial.println("[CERT] clock is not synced; wait for NTP or use 'time set'");
        return false;
    }

    // Fail at command time, not after the user has entered the token in HAOS,
    // when a previous success left a committed CA that cannot be re-signed.
    String error;
    if (!certAuthority::ensureCaKey(error)) {
        Serial.println("[CERT] " + error);
        return false;
    }

    const uint32_t value = esp_random();
    char buffer[10] = {};
    snprintf(buffer, sizeof(buffer), "%04X-%04X",
             static_cast<unsigned>((value >> 16) & 0xFFFF),
             static_cast<unsigned>(value & 0xFFFF));
    currentToken = buffer;
    deadlineMs = millis() + SIGN_WINDOW_MS;
    active = true;

    server.begin();
    Serial.println("[CERT] one-time signing window open for 10 minutes");
    Serial.println("[CERT] open the SplitFlap MQTT TLS app in Home Assistant");
    Serial.println("[CERT] device: " + WiFi.localIP().toString());
    Serial.println("[CERT] token: " + currentToken);
    return true;
}

void stop() {
    if (!active) return;
    server.close();
    active = false;
    currentToken = "";
    deadlineMs = 0;
    certAuthority::wipeCaKey();
}

void loop() {
    if (!active) return;
    if (millis() >= deadlineMs) {
        Serial.println("[CERT] signing window expired");
        certServer::stop();
        return;
    }
    server.handleClient();
}

bool isActive() {
    return active;
}

String url() {
    if (!active) return String();
    return String("http://") + WiFi.localIP().toString() + ":" +
           String(CERT_SERVER_PORT);
}

String token() {
    return currentToken;
}

unsigned long remainingSeconds() {
    if (!active) return 0;
    const long remaining = static_cast<long>(deadlineMs - millis());
    return remaining > 0 ? static_cast<unsigned long>(remaining / 1000UL) : 0;
}

}  // namespace certServer
