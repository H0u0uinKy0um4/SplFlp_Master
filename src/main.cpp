#include <Arduino.h>
#include <WebSerialConsole.h>
#include <WiFi.h>
#include "BusTrace.h"
#include "ModuleRuntime.h"
#include "Rs485Link.h"
#include "console/CaCommands.h"
#include "console/SetupWizard.h"
#include "console/TimeCommands.h"
#include "device/DeviceConfig.h"
#include "network/MqttServerConfig.h"
#include "network/WifiMqttHandler.h"
#include "security/Esp32OtaAuthorizer.h"
#include "time/TimeSync.h"

namespace {

String commandBuffer;

void printMqttServer() {
    Serial.print("[MQTT] broker ");
    Serial.print(mqttServerConfig::host());
    Serial.print(":");
    Serial.print(mqttServerConfig::port());
    Serial.println(mqttServerConfig::isOverridden() ? " (stored)"
                                                    : " (secrets.h)");
}

void printMqttUsage() {
    Serial.println("[MQTT] usage:");
    Serial.println("  mqtt                 show the current broker endpoint");
    Serial.println("  mqtt <host> [port]   persist and use a new broker host");
    Serial.println("  mqtt <host>:<port>   same, with a colon separator");
    Serial.println("  mqtt reset           fall back to MQTT_HOST/MQTT_PORT");
}

void handleMqttCommand(const String& line) {
    String rest = line.substring(4);  // drop "mqtt"
    rest.trim();

    if (rest.length() == 0 || rest.equalsIgnoreCase("status")) {
        printMqttServer();
        return;
    }
    if (rest.equalsIgnoreCase("help")) {
        printMqttUsage();
        return;
    }
    if (rest.equalsIgnoreCase("reset") || rest.equalsIgnoreCase("clear")) {
        resetMqttServer();
        Serial.println("[MQTT] reverted to secrets.h");
        printMqttServer();
        return;
    }

    String host = rest;
    uint16_t port = mqttServerConfig::port();
    const int colon = rest.indexOf(':');
    const int space = rest.indexOf(' ');
    if (colon >= 0) {
        host = rest.substring(0, colon);
        port = static_cast<uint16_t>(rest.substring(colon + 1).toInt());
    } else if (space >= 0) {
        host = rest.substring(0, space);
        String portText = rest.substring(space + 1);
        portText.trim();
        if (portText.length() > 0) {
            port = static_cast<uint16_t>(portText.toInt());
        }
    }
    host.trim();

    if (!setMqttServer(host, port)) {
        Serial.println("[MQTT] invalid host or port; nothing changed");
        printMqttUsage();
        return;
    }
    Serial.println("[MQTT] endpoint saved");
    printMqttServer();
}

bool isMqttCommand(const String& line) {
    return line == "mqtt" || line.startsWith("mqtt ");
}

const char* wifiStatusName(wl_status_t status) {
    switch (status) {
        case WL_IDLE_STATUS: return "idle";
        case WL_NO_SSID_AVAIL: return "no SSID available";
        case WL_CONNECT_FAILED: return "connect failed";
        case WL_CONNECTION_LOST: return "connection lost";
        case WL_DISCONNECTED: return "disconnected";
        case WL_CONNECTED: return "connected";
        default: return "unknown";
    }
}

// Link diagnostics for the browser console: the association state alone does
// not explain an unreachable console, the signal and the pairing (BSSID,
// channel) do.
void printWifiStatus() {
    const wl_status_t status = WiFi.status();
    Serial.print("[WIFI] status: ");
    Serial.println(wifiStatusName(status));
    if (status != WL_CONNECTED) return;

    Serial.print("[WIFI] SSID: ");
    Serial.print(WiFi.SSID());
    Serial.print("  BSSID: ");
    Serial.print(WiFi.BSSIDstr());
    Serial.print("  channel: ");
    Serial.println(WiFi.channel());
    Serial.print("[WIFI] RSSI: ");
    Serial.print(WiFi.RSSI());
    Serial.print(" dBm  tx power: ");
    Serial.print(WiFi.getTxPower());
    Serial.print(" (0.25 dBm units)  sleep: ");
    Serial.println(WiFi.getSleep() ? "enabled" : "disabled");
    Serial.print("[WIFI] IP: ");
    Serial.print(WiFi.localIP());
    Serial.print("  gateway: ");
    Serial.print(WiFi.gatewayIP());
    Serial.print("  DNS: ");
    Serial.print(WiFi.dnsIP(0));
    Serial.print(" ");
    Serial.println(WiFi.dnsIP(1));
}

bool isWifiCommand(const String& line) {
    return line == "wifi" || line == "wifi status";
}

const char* masked(const String& value) {
    return value.length() > 0 ? "********" : "<none>";
}

void printSetupStatus() {
    Serial.print("[SETUP] WiFi SSID: ");
    Serial.print(deviceConfig::wifiSsid());
    Serial.println(deviceConfig::hasWifiOverride() ? " (stored)"
                                                   : " (secrets.h)");
    Serial.print("[SETUP] WiFi password: ");
    Serial.println(masked(deviceConfig::wifiPassword()));

    Serial.print("[SETUP] MQTT user: ");
    Serial.print(deviceConfig::mqttUser().length() > 0 ? deviceConfig::mqttUser()
                                                       : String("<anonymous>"));
    Serial.println(deviceConfig::hasMqttCredentialsOverride() ? " (stored)"
                                                              : " (secrets.h)");
    Serial.print("[SETUP] MQTT password: ");
    Serial.println(masked(deviceConfig::mqttPassword()));
    caCommands::printStatus();
}

void printSetupUsage() {
    Serial.println("[SETUP] usage:");
    Serial.println("  setup         guided WiFi / MQTT provisioning");
    Serial.println("  setup show    show current settings (secrets masked)");
    Serial.println("  setup reset   forget stored settings and use secrets.h");
}

void handleSetupCommand(const String& line) {
    String rest = line.substring(5);  // drop "setup"
    rest.trim();

    if (rest.length() == 0) {
        setupWizard::begin();
        return;
    }
    if (rest.equalsIgnoreCase("show") || rest.equalsIgnoreCase("status")) {
        printSetupStatus();
        return;
    }
    if (rest.equalsIgnoreCase("help")) {
        printSetupUsage();
        return;
    }
    if (rest.equalsIgnoreCase("reset") || rest.equalsIgnoreCase("clear")) {
        deviceConfig::clearWifi();
        deviceConfig::clearMqttCredentials();
        resetMqttServer();
        reloadDeviceConfig();
        Serial.println("[SETUP] stored settings removed");
        printSetupStatus();
        printMqttServer();
        return;
    }

    Serial.println("[SETUP] unknown subcommand");
    printSetupUsage();
}

bool isSetupCommand(const String& line) {
    return line == "setup" || line.startsWith("setup ");
}

// Non-blocking replacement for readStringUntil(). WebSerial already echoes
// input to browser clients; the hardware side is echoed here so USB-only
// users can see what they type even with local echo disabled in their terminal.
bool readCommandLine(String& line) {
    while (Serial.available() > 0) {
        const int value = Serial.read();
        if (value < 0) return false;
        const char c = static_cast<char>(value);

        if (c == '\r') continue;
        if (c == '\n') {
            line = commandBuffer;
            commandBuffer = "";
            line.trim();
            return line.length() > 0;
        }
        if (c == '\b' || c == 0x7f) {
            if (commandBuffer.length() > 0) {
                commandBuffer.remove(commandBuffer.length() - 1);
                WebSerialDetail::getHWSerial().print("\b \b");
            }
            continue;
        }
        if (c < 32 || commandBuffer.length() >= 256) continue;

        commandBuffer += c;
        WebSerialDetail::getHWSerial().write(c);
    }
    return false;
}

}  // namespace

void setup() {
    Serial.begin(115200);
    delay(500);

    // Register console sources before anything is logged.
    busTraceBegin();

    // Runtime settings must be loaded before WiFi or MQTT reads them.
    deviceConfig::begin();
    timeSync::begin();

    rs485Begin();

    // Non-blocking WiFi start: the device still boots when the router is not
    // up yet, and associates later from handleMqtt().
    beginWifi();
    // Start the console before pairing initialization so the first-boot secret
    // is available both on USB serial and in browser scrollback.
    WebSerial.beginWeb();
    // setupMqtt() calls masterControl.begin(), which initializes NVS pairing.
    setupMqtt();
    printMqttServer();
    printSetupStatus();
    Serial.println("[SETUP] type 'setup' to provision this device");
    moduleRuntime.begin();
}

void loop() {
    // Serves the console page, pumps the WebSocket and bridges USB serial.
    WebSerial.loop();
    // Persists the clock so a later boot without NTP still passes the TLS
    // validity check, and logs the transition when SNTP finally locks on.
    timeSync::loop();
    handleMqtt();

    // A pasted CA PEM owns the RX path until its terminating '.' line.
    if (caCommands::loop()) {
        yield();
        return;
    }

    if (setupWizard::loop()) {
        yield();
        return;
    }

    String line;
    if (readCommandLine(line)) {
        if (line == "!pair") {
            esp32OtaAuthorizer.rotate();
        } else if (line == "printsecret") {
            esp32OtaAuthorizer.printSecret();
        } else if (isSetupCommand(line)) {
            handleSetupCommand(line);
        } else if (caCommands::isCaCommand(line)) {
            caCommands::handleCaCommand(line);
        } else if (timeCommands::isTimeCommand(line)) {
            timeCommands::handleTimeCommand(line);
        } else if (isMqttCommand(line)) {
            handleMqttCommand(line);
        } else if (isWifiCommand(line)) {
            printWifiStatus();
        } else {
            rs485SendLine(line);
        }
    }

    yield();
}
