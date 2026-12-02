#include "console/CaCommands.h"

#include <WebSerialConsole.h>

#include "device/DeviceConfig.h"
#include "network/WifiMqttHandler.h"
#include "ota/Sha256.h"

namespace {

using WebSerialDetail::getHWSerial;

constexpr size_t MAX_PEM_LINE_LENGTH = 200;

bool pasting = false;
String pastedPem;
String pasteLine;

void printUsage() {
    Serial.println("[CA] usage:");
    Serial.println("  ca               show stored CA status");
    Serial.println("  ca set           paste the public CA PEM, end with a '.' line");
    Serial.println("  ca show          print the stored CA certificate");
    Serial.println("  ca reset         forget the CA and disconnect MQTT");
}

bool isCertificatePem(const String& pem) {
    return pem.startsWith("-----BEGIN CERTIFICATE-----") &&
           pem.indexOf("-----END CERTIFICATE-----") > 0 &&
           pem.length() <= static_cast<int>(deviceConfig::MAX_CA_CERT_LENGTH);
}

void finishPaste(bool save) {
    if (save && isCertificatePem(pastedPem)) {
        sf::Sha256 sha;
        sha.update(reinterpret_cast<const uint8_t*>(pastedPem.c_str()),
                   pastedPem.length());
        char hex[65] = {};
        sha.hex(hex);
        const String fingerprint = String("sha256:") + hex;

        if (deviceConfig::setCaCert(pastedPem, fingerprint)) {
            applyMqttTlsConfig();
            Serial.println("[CA] public CA saved; TLS will use it on reconnect");
            Serial.print("[CA] fingerprint: ");
            Serial.println(fingerprint);
        } else {
            Serial.println("[CA] failed to store the CA certificate");
        }
    } else if (save) {
        Serial.println("[CA] invalid PEM or certificate too large; nothing saved");
    } else {
        Serial.println("[CA] cancelled; nothing saved");
    }

    pasting = false;
    pastedPem = "";
    pasteLine = "";
}

}  // namespace

namespace caCommands {

void printStatus() {
    Serial.print("[CA] certificate: ");
    if (!deviceConfig::hasCaCert()) {
        Serial.println("absent; paste the add-on CA with 'ca set'");
        return;
    }
    Serial.print("present, fingerprint ");
    Serial.println(deviceConfig::caFingerprint());
}

bool isCaCommand(const String& line) {
    return line == "ca" || line.startsWith("ca ");
}

void handleCaCommand(const String& line) {
    if (pasting) {
        Serial.println("[CA] paste is already active; finish with '.' or Ctrl+C");
        return;
    }

    String rest = line.substring(2);
    rest.trim();

    if (rest.length() == 0 || rest.equalsIgnoreCase("status")) {
        printStatus();
        return;
    }
    if (rest.equalsIgnoreCase("help")) {
        printUsage();
        return;
    }
    if (rest.equalsIgnoreCase("set")) {
        pasting = true;
        pastedPem = "";
        pasteLine = "";
        Serial.println("[CA] paste the public CA PEM, one line at a time;");
        Serial.println("[CA] finish with a single '.' line (Ctrl+C cancels)");
        return;
    }
    if (rest.equalsIgnoreCase("show")) {
        if (!deviceConfig::hasCaCert()) {
            Serial.println("[CA] no CA certificate; run 'ca set' first");
            return;
        }
        Serial.println("[CA] public CA certificate:");
        Serial.println(deviceConfig::caCertPem());
        return;
    }
    if (rest.equalsIgnoreCase("reset")) {
        deviceConfig::clearCaCert();
        applyMqttTlsConfig();
        Serial.println("[CA] CA forgotten; MQTT will fail closed until 'ca set'");
        return;
    }

    Serial.println("[CA] unknown subcommand");
    printUsage();
}

bool loop() {
    if (!pasting) return false;

    while (Serial.available() > 0) {
        const int value = Serial.read();
        if (value < 0) return true;
        const char c = static_cast<char>(value);

        if (c == 3) {  // Ctrl+C
            finishPaste(false);
            return true;
        }
        if (c == '\r') continue;
        if (c == '\n') {
            if (pasteLine == ".") {
                finishPaste(true);
                return true;
            }
            pastedPem += pasteLine;
            pastedPem += '\n';
            pasteLine = "";
            continue;
        }
        if (c == '\b' || c == 0x7f) {
            if (pasteLine.length() > 0) {
                pasteLine.remove(pasteLine.length() - 1);
                getHWSerial().print("\b \b");
            }
            continue;
        }
        if (c < 32 || pasteLine.length() >= MAX_PEM_LINE_LENGTH) continue;

        pasteLine += c;
        getHWSerial().write(c);
    }
    return true;
}

}  // namespace caCommands
