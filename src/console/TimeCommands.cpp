#include "console/TimeCommands.h"

#include <Arduino.h>
#include <cstdlib>

#include "time/TimeSync.h"

namespace {

void printUsage() {
    Serial.println("[TIME] usage:");
    Serial.println("  time              show NTP clock state");
    Serial.println("  time set <epoch>  set the clock manually (persisted)");
    Serial.println("  time probe        test DNS and UDP 123 for that server");
    Serial.println("  ntp               show the current NTP server");
    Serial.println("  ntp <server>      set it (hostname or dotted IP, no spaces)");
}

}  // namespace

namespace timeCommands {

bool isTimeCommand(const String& line) {
    return line == "time" || line.startsWith("time ") || line == "ntp" ||
           line.startsWith("ntp ");
}

void handleTimeCommand(const String& line) {
    if (line == "time" || line.equalsIgnoreCase("time status") ||
        line == "ntp") {
        Serial.print("[TIME] NTP server: ");
        Serial.println(timeSync::ntpServer());
        Serial.print("[TIME] clock: ");
        Serial.println(timeSync::status());
        return;
    }
    if (line.equalsIgnoreCase("time help") || line.equalsIgnoreCase("ntp help")) {
        printUsage();
        return;
    }
    if (line.equalsIgnoreCase("time probe") ||
        line.equalsIgnoreCase("ntp probe")) {
        timeSync::probe();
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
            Serial.print("[TIME] invalid NTP server name: ");
            Serial.println(server);
            Serial.println("[TIME] use a hostname or IP such as pool.ntp.org");
            return;
        }
        Serial.print("[TIME] NTP server set to ");
        Serial.println(server);
        return;
    }

    Serial.println("[TIME] unknown subcommand");
    printUsage();
}

}  // namespace timeCommands
