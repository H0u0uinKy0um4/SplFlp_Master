#include "console/SetupWizard.h"

#include <WebSerialConsole.h>
#include <cctype>

#include "device/DeviceConfig.h"
#include "network/MqttServerConfig.h"
#include "network/WifiMqttHandler.h"

namespace setupWizard {
void cancel();
}  // namespace setupWizard

namespace {

using WebSerialDetail::getHWSerial;

enum class Step {
    Idle,
    WifiSsid,
    WifiPassword,
    MqttHost,
    MqttPort,
    MqttUser,
    MqttPassword,
};

constexpr size_t MAX_INPUT_LENGTH = 128;

Step step = Step::Idle;
String inputBuffer;
bool secretPaused = false;

String pendingWifiSsid;
String pendingWifiPassword;
String pendingMqttHost;
String pendingMqttPort;
String pendingMqttUser;
String pendingMqttPassword;

bool isSecretStep(Step value) {
    return value == Step::WifiPassword || value == Step::MqttPassword;
}

void pauseForSecret() {
    if (secretPaused) return;
    // The prompt has already been printed as a complete line. Pausing from
    // here keeps both typed characters and scrollback free of the secret.
    WebSerial.pause();
    secretPaused = true;
}

void resumeSecret() {
    if (!secretPaused) return;
    WebSerial.resume();
    secretPaused = false;
}

void echoCharacter(char c, bool secret) {
    if (secret) {
        getHWSerial().write('*');
    } else {
        // WebSerial echoes to browser clients; the USB side needs its own
        // copy so a terminal without local echo still shows what was typed.
        getHWSerial().write(c);
    }
}

void echoBackspace() {
    getHWSerial().print("\b \b");
}

// Non-blocking line reader. The firmware's old readStringUntil() blocked in
// loop(); the wizard needs to keep serving MQTT and the console between keys.
bool readLine(String& out) {
    while (Serial.available() > 0) {
        const int value = Serial.read();
        if (value < 0) return false;
        const char c = static_cast<char>(value);

        if (c == 3) {  // Ctrl+C
            inputBuffer = "";
            resumeSecret();
            setupWizard::cancel();
            return false;
        }
        if (c == '\r') continue;
        if (c == '\n') {
            out = inputBuffer;
            inputBuffer = "";
            return true;
        }
        if (c == '\b' || c == 0x7f) {
            if (inputBuffer.length() > 0) {
                inputBuffer.remove(inputBuffer.length() - 1);
                echoBackspace();
            }
            continue;
        }
        if (c < 32 || inputBuffer.length() >= MAX_INPUT_LENGTH) continue;

        inputBuffer += c;
        echoCharacter(c, secretPaused);
    }
    return false;
}

void finishLine(bool secret) {
    if (secret) {
        // Resume before printing so the terminating newline reaches both the
        // USB console and browser clients. No secret text is included.
        resumeSecret();
        Serial.println();
    } else {
        // WebSerial already emitted a newline to browsers; only USB needs it.
        getHWSerial().println();
    }
}

void printPrompt(const String& label, const String& current) {
    Serial.print("[SETUP] ");
    Serial.print(label);
    Serial.print(" [");
    Serial.print(current);
    Serial.println("]:");
}

void printSecretPrompt(const String& label) {
    Serial.println("[SETUP] " + label);
    pauseForSecret();
}

void beginStep(Step next) {
    step = next;
    inputBuffer = "";

    switch (next) {
        case Step::WifiSsid:
            printPrompt("WiFi SSID", pendingWifiSsid);
            break;
        case Step::WifiPassword:
            printSecretPrompt("WiFi password (hidden; '-' keeps current, empty = none):");
            break;
        case Step::MqttHost:
            printPrompt("Home Assistant address", pendingMqttHost);
            break;
        case Step::MqttPort:
            printPrompt("MQTT port", pendingMqttPort);
            break;
        case Step::MqttUser:
            printPrompt("MQTT user ('-' keeps current, empty = anonymous)", pendingMqttUser);
            break;
        case Step::MqttPassword:
            printSecretPrompt("MQTT password (hidden; '-' keeps current, empty = none):");
            break;
        case Step::Idle:
            break;
    }
}

String keepOrDefault(const String& value, const String& current) {
    return value.length() == 0 ? current : value;
}

String keepSecret(const String& value, const String& current) {
    return value == "-" ? current : value;
}

bool parsePort(const String& text, uint16_t& out) {
    if (text.length() == 0 || text.length() > 5) return false;
    for (int i = 0; i < text.length(); i++) {
        if (!isdigit(static_cast<unsigned char>(text[i]))) return false;
    }
    const long value = text.toInt();
    if (value < 1 || value > 65535) return false;
    out = static_cast<uint16_t>(value);
    return true;
}

void saveAndFinish() {
    uint16_t port = 0;
    if (!deviceConfig::isValidWifiSsid(pendingWifiSsid) ||
        !deviceConfig::isValidWifiPassword(pendingWifiPassword) ||
        !mqttServerConfig::isValidHost(pendingMqttHost) ||
        !parsePort(pendingMqttPort, port) ||
        !deviceConfig::isValidMqttUser(pendingMqttUser) ||
        !deviceConfig::isValidMqttPassword(pendingMqttPassword)) {
        Serial.println("[SETUP] one or more values are invalid; nothing was saved");
        beginStep(Step::WifiSsid);
        return;
    }

    // All fields are validated before the first write, so a failed save never
    // leaves a half-provisioned device.
    if (!setMqttServer(pendingMqttHost, port) ||
        !deviceConfig::setWifi(pendingWifiSsid, pendingWifiPassword) ||
        !deviceConfig::setMqttCredentials(pendingMqttUser, pendingMqttPassword)) {
        Serial.println("[SETUP] failed to store settings; re-run setup to retry");
        beginStep(Step::WifiSsid);
        return;
    }

    reloadDeviceConfig();
    step = Step::Idle;
    Serial.println("[SETUP] saved; reconnecting with the new settings");
}

void processLine(const String& value) {
    if (value.equalsIgnoreCase("cancel")) {
        setupWizard::cancel();
        return;
    }

    switch (step) {
        case Step::WifiSsid:
            pendingWifiSsid = keepOrDefault(value, pendingWifiSsid);
            beginStep(Step::WifiPassword);
            break;
        case Step::WifiPassword:
            pendingWifiPassword = keepSecret(value, pendingWifiPassword);
            beginStep(Step::MqttHost);
            break;
        case Step::MqttHost:
            pendingMqttHost = keepOrDefault(value, pendingMqttHost);
            beginStep(Step::MqttPort);
            break;
        case Step::MqttPort:
            pendingMqttPort = keepOrDefault(value, pendingMqttPort);
            beginStep(Step::MqttUser);
            break;
        case Step::MqttUser:
            pendingMqttUser = keepSecret(value, pendingMqttUser);
            beginStep(Step::MqttPassword);
            break;
        case Step::MqttPassword:
            pendingMqttPassword = keepSecret(value, pendingMqttPassword);
            saveAndFinish();
            break;
        case Step::Idle:
            break;
    }
}

}  // namespace

namespace setupWizard {

void begin() {
    if (step != Step::Idle) {
        Serial.println("[SETUP] wizard is already running");
        return;
    }
    if (WebSerial.clientCount() > 0) {
        Serial.println("[SETUP] close the browser console; provisioning is USB-only");
        return;
    }

    pendingWifiSsid = deviceConfig::wifiSsid();
    pendingWifiPassword = deviceConfig::wifiPassword();
    pendingMqttHost = mqttServerConfig::host();
    pendingMqttPort = String(mqttServerConfig::port());
    pendingMqttUser = deviceConfig::mqttUser();
    pendingMqttPassword = deviceConfig::mqttPassword();

    Serial.println("[SETUP] SplitFlap provisioning (Ctrl+C or 'cancel' to abort)");
    beginStep(Step::WifiSsid);
}

bool loop() {
    if (step == Step::Idle) return false;

    // A browser client shares the same RX path as USB. Refuse it while the
    // wizard owns that path so secrets cannot be provisioned from the LAN.
    if (WebSerial.clientCount() > 0) {
        resumeSecret();
        step = Step::Idle;
        inputBuffer = "";
        Serial.println(
            "[SETUP] browser console connected; provisioning cancelled; "
            "nothing was saved");
        return true;
    }

    String value;
    // While active the wizard owns the whole RX path, including partial
    // lines, so the normal command reader must not consume the same bytes.
    if (!readLine(value)) return true;

    const bool secret = isSecretStep(step);
    finishLine(secret);
    processLine(value);
    return true;
}

bool isActive() {
    return step != Step::Idle;
}

void cancel() {
    resumeSecret();
    step = Step::Idle;
    inputBuffer = "";
    Serial.println("[SETUP] cancelled; nothing was saved");
}

}  // namespace setupWizard
