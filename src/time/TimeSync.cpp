#include "time/TimeSync.h"

#include <Preferences.h>
#include <Arduino.h>
#include <sys/time.h>
#include <time.h>

namespace {

constexpr char PREF_NAMESPACE[] = "splitflap";
constexpr char KEY_NTP_SERVER[] = "ntpServer";
constexpr char DEFAULT_NTP_SERVER[] = "pool.ntp.org";

Preferences prefs;
String serverName = DEFAULT_NTP_SERVER;

}  // namespace

namespace timeSync {

void begin() {
    prefs.begin(PREF_NAMESPACE, false);
    serverName = prefs.getString(KEY_NTP_SERVER, DEFAULT_NTP_SERVER);
    if (serverName.length() == 0) serverName = DEFAULT_NTP_SERVER;

    // GMT offset and daylight saving are zero: certificate validity uses UTC
    // and the clock is only used for validity checks, not local display.
    configTime(0, 0, serverName.c_str());
}

bool synced() {
    return time(nullptr) >= MIN_VALID_EPOCH;
}

bool waitForSync(unsigned long timeoutMs) {
    const unsigned long deadline = millis() + timeoutMs;
    while (!synced() && millis() < deadline) {
        delay(250);
        yield();
    }
    return synced();
}

String status() {
    if (!synced()) return String("unsynced");

    char buffer[32];
    snprintf(buffer, sizeof(buffer), "%lld", static_cast<long long>(time(nullptr)));
    return String(buffer);
}

bool setEpoch(time_t epoch) {
    if (epoch < MIN_VALID_EPOCH) return false;

    struct timeval tv;
    tv.tv_sec = epoch;
    tv.tv_usec = 0;
    return settimeofday(&tv, nullptr) == 0;
}

String ntpServer() {
    return serverName;
}

bool setNtpServer(const String& server) {
    if (server.length() == 0 || server.length() > 63) return false;

    prefs.putString(KEY_NTP_SERVER, server);
    serverName = server;
    configTime(0, 0, serverName.c_str());
    return true;
}

}  // namespace timeSync
