#include "console/CertCommands.h"

#include <Arduino.h>
#include <cstdlib>

#include "cert/CertAuthority.h"
#include "cert/CertServer.h"
#include "network/WifiMqttHandler.h"
#include "time/TimeSync.h"

namespace {

void printCertStatus() {
    Serial.print("[CERT] CA certificate: ");
    Serial.println(certAuthority::hasCaCert() ? "present" : "absent");
    if (certAuthority::hasCaCert()) {
        Serial.print("[CERT] fingerprint: ");
        Serial.println(certAuthority::caFingerprint());
    }
    Serial.print("[CERT] CA private key: ");
    Serial.println(certAuthority::hasCaKey() ? "in memory" : "wiped");
    Serial.print("[CERT] signing endpoint: ");
    if (certServer::isActive()) {
        Serial.print("open for ");
        Serial.print(certServer::remainingSeconds());
        Serial.println("s");
        Serial.print("[CERT] URL: ");
        Serial.println(certServer::url());
        Serial.print("[CERT] token: ");
        Serial.println(certServer::token());
    } else {
        Serial.println("closed");
    }
}

void printCertUsage() {
    Serial.println("[CERT] usage:");
    Serial.println("  cert              show provisioning status");
    Serial.println("  cert serve        open the one-time signing endpoint");
    Serial.println("  cert stop         close it early");
    Serial.println("  cert show         print the device CA certificate");
    Serial.println("  cert reset        wipe the CA and start over");
}

void printTimeUsage() {
    Serial.println("[TIME] usage:");
    Serial.println("  time              show NTP clock state");
    Serial.println("  time set <epoch>  set the clock manually");
    Serial.println("  ntp <server>      set the NTP server");
}

}  // namespace

namespace certCommands {

bool isCertCommand(const String& line) {
    return line == "cert" || line.startsWith("cert ");
}

void handleCertCommand(const String& line) {
    String rest = line.substring(4);
    rest.trim();

    if (rest.length() == 0 || rest.equalsIgnoreCase("status")) {
        printCertStatus();
        return;
    }
    if (rest.equalsIgnoreCase("help")) {
        printCertUsage();
        return;
    }
    if (rest.equalsIgnoreCase("serve")) {
        certServer::start();
        return;
    }
    if (rest.equalsIgnoreCase("stop")) {
        certServer::stop();
        Serial.println("[CERT] signing endpoint closed");
        return;
    }
    if (rest.equalsIgnoreCase("show")) {
        if (!certAuthority::hasCaCert()) {
            Serial.println("[CERT] no CA certificate; run 'cert serve' first");
            return;
        }
        Serial.println("[CERT] CA certificate (public):");
        Serial.println(certAuthority::caCertPem());
        return;
    }
    if (rest.equalsIgnoreCase("reset")) {
        certServer::stop();
        certAuthority::reset();
        reloadDeviceConfig();
        Serial.println("[CERT] CA wiped; run 'cert serve' and reinstall in HAOS");
        return;
    }

    Serial.println("[CERT] unknown subcommand");
    printCertUsage();
}

bool isTimeCommand(const String& line) {
    return line == "time" || line.startsWith("time ") || line == "ntp" ||
           line.startsWith("ntp ");
}

void handleTimeCommand(const String& line) {
    if (line == "time" || line.equalsIgnoreCase("time status")) {
        Serial.print("[TIME] NTP server: ");
        Serial.println(timeSync::ntpServer());
        Serial.print("[TIME] clock: ");
        Serial.println(timeSync::status());
        return;
    }
    if (line.equalsIgnoreCase("time help") || line.equalsIgnoreCase("ntp help")) {
        printTimeUsage();
        return;
    }
    if (line.startsWith("time set ")) {
        String value = line.substring(9);
        value.trim();
        const long long epoch = atoll(value.c_str());
        if (!timeSync::setEpoch(static_cast<time_t>(epoch))) {
            Serial.println("[TIME] invalid epoch; use a Unix timestamp >= 1704067200");
            return;
        }
        Serial.print("[TIME] clock set to ");
        Serial.println(timeSync::status());
        return;
    }
    if (line.startsWith("ntp ")) {
        String server = line.substring(4);
        server.trim();
        if (!timeSync::setNtpServer(server)) {
            Serial.println("[TIME] invalid NTP server name");
            return;
        }
        Serial.print("[TIME] NTP server set to ");
        Serial.println(server);
        return;
    }

    Serial.println("[TIME] unknown subcommand");
    printTimeUsage();
}

}  // namespace certCommands
