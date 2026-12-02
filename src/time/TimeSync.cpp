#include "time/TimeSync.h"

#include <Preferences.h>
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <lwip/dns.h>
#include <lwip/priv/tcpip_priv.h>
#include <sys/time.h>
#include <time.h>

namespace {

constexpr char PREF_NAMESPACE[] = "splitflap";
constexpr char KEY_NTP_SERVER[] = "ntpServer";
constexpr char KEY_LAST_EPOCH[] = "lastEpoch";
constexpr char DEFAULT_NTP_SERVER[] = "pool.ntp.org";
constexpr unsigned long PERSIST_INTERVAL_MS = 6UL * 60UL * 60UL * 1000UL;
// Retry while unsynced: a first DNS lookup can fail right after association
// and lwIP keeps polling a name it could not resolve.
constexpr unsigned long NTP_RETRY_INTERVAL_MS = 5UL * 60UL * 1000UL;

constexpr uint16_t NTP_PORT = 123;
constexpr size_t NTP_PACKET_SIZE = 48;
constexpr unsigned long NTP_PROBE_TIMEOUT_MS = 3000;
constexpr unsigned long NTP_DNS_TIMEOUT_MS = 3000;
// Seconds between 1900-01-01 (NTP epoch) and 1970-01-01 (Unix epoch).
constexpr uint32_t NTP_UNIX_OFFSET = 2208988800UL;

Preferences prefs;
String serverName = DEFAULT_NTP_SERVER;
bool persistedSinceSync = false;
unsigned long lastPersistMs = 0;
unsigned long lastStartMs = 0;
bool announcedSync = false;

// A hostname or dotted address, never a command line. A stored value with
// spaces (for example "ntp 1.2.3.4") would otherwise be polled forever.
bool isValidServerName(const String& server) {
    if (server.length() == 0 || server.length() > 63) return false;
    for (size_t i = 0; i < server.length(); ++i) {
        const char c = server[i];
        const bool allowed = (c >= 'a' && c <= 'z') ||
                             (c >= 'A' && c <= 'Z') ||
                             (c >= '0' && c <= '9') || c == '.' ||
                             c == '-' || c == ':';
        if (!allowed) return false;
    }
    return true;
}

bool applyEpoch(time_t epoch) {
    struct timeval tv;
    tv.tv_sec = epoch;
    tv.tv_usec = 0;
    return settimeofday(&tv, nullptr) == 0;
}

void persistClock() {
    prefs.putULong64(KEY_LAST_EPOCH,
                     static_cast<uint64_t>(time(nullptr)));
}

struct DnsLookup {
    SemaphoreHandle_t done = nullptr;
    ip_addr_t address;
    bool ok = false;
};

// Called from the lwIP thread once resolution completes.
void onDnsFound(const char* /*name*/, const ip_addr_t* ip, void* arg) {
    auto* lookup = static_cast<DnsLookup*>(arg);
    if (ip != nullptr) {
        lookup->address = *ip;
        lookup->ok = true;
    }
    xSemaphoreGive(lookup->done);
}

// The transmit timestamp sits at offset 40 of the 48-byte SNTP reply.
uint32_t transmitTimestamp(const uint8_t* packet) {
    return (static_cast<uint32_t>(packet[40]) << 24) |
           (static_cast<uint32_t>(packet[41]) << 16) |
           (static_cast<uint32_t>(packet[42]) << 8) |
           static_cast<uint32_t>(packet[43]);
}

}  // namespace

namespace timeSync {

void begin() {
    prefs.begin(PREF_NAMESPACE, false);
    serverName = prefs.getString(KEY_NTP_SERVER, DEFAULT_NTP_SERVER);
    if (!isValidServerName(serverName)) serverName = DEFAULT_NTP_SERVER;

    // Restore a previously observed clock immediately. This keeps TLS usable on
    // an offline LAN while SNTP is unavailable, and still allows SNTP to correct
    // the clock later. Certificate validity still bounds how stale it may be.
    const uint64_t stored = prefs.getULong64(KEY_LAST_EPOCH, 0);
    if (stored >= static_cast<uint64_t>(MIN_VALID_EPOCH)) {
        if (applyEpoch(static_cast<time_t>(stored))) {
            Serial.print("[TIME] restored stored clock ");
            Serial.println(status());
        }
    }
}

void start() {
    // GMT offset and daylight saving are zero: certificate validity uses UTC
    // and the clock is only used for validity checks, not local display.
    configTime(0, 0, serverName.c_str());
    lastStartMs = millis();
    Serial.print("[TIME] requesting NTP from ");
    Serial.println(serverName);
}

void loop() {
    if (!synced()) {
        persistedSinceSync = false;
        announcedSync = false;

        // configTime() only runs once per association; without a retry an
        // early DNS failure leaves the device unsynced until the next reboot.
        const unsigned long now = millis();
        if (lastStartMs != 0 && now - lastStartMs >= NTP_RETRY_INTERVAL_MS) {
            Serial.println("[TIME] still unsynced, retrying NTP");
            start();
        }
        return;
    }

    // Log the lock-on once per sync. "usable" rather than "NTP synced"
    // because a clock restored from NVS also satisfies the gate.
    if (!announcedSync) {
        announcedSync = true;
        Serial.print("[TIME] clock usable, epoch ");
        Serial.println(status());
    }

    const unsigned long now = millis();
    if (!persistedSinceSync || now - lastPersistMs >= PERSIST_INTERVAL_MS) {
        persistClock();
        persistedSinceSync = true;
        lastPersistMs = now;
    }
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
    if (!applyEpoch(epoch)) return false;

    prefs.putULong64(KEY_LAST_EPOCH, static_cast<uint64_t>(epoch));
    persistedSinceSync = true;
    lastPersistMs = millis();
    return true;
}

String ntpServer() {
    return serverName;
}

bool setNtpServer(const String& server) {
    if (!isValidServerName(server)) return false;

    prefs.putString(KEY_NTP_SERVER, server);
    serverName = server;
    start();
    return true;
}

void probe() {
    Serial.print("[TIME] probe: server ");
    Serial.println(serverName);

    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("[TIME] probe: WiFi is not connected; SNTP cannot run");
        return;
    }

    DnsLookup lookup;
    lookup.done = xSemaphoreCreateBinary();
    if (lookup.done == nullptr) {
        Serial.println("[TIME] probe: could not allocate a DNS semaphore");
        return;
    }

    // dns_gethostbyname() runs on the lwIP thread and needs the core lock.
    // WiFi.hostByName() is avoided: in this core it calls dns_clear_cache()
    // without the lock and asserts on the first lookup.
    if (ipaddr_aton(serverName.c_str(), &lookup.address)) {
        lookup.ok = true;
    } else {
        err_t err;
        LOCK_TCPIP_CORE();
        err = dns_gethostbyname(serverName.c_str(), &lookup.address, onDnsFound,
                                &lookup);
        UNLOCK_TCPIP_CORE();

        if (err == ERR_OK) {
            lookup.ok = true;
        } else if (err == ERR_INPROGRESS) {
            xSemaphoreTake(lookup.done, pdMS_TO_TICKS(NTP_DNS_TIMEOUT_MS));
        }
    }
    vSemaphoreDelete(lookup.done);

    if (!lookup.ok) {
        Serial.print("[TIME] probe: DNS lookup failed; resolver is ");
        Serial.println(WiFi.dnsIP());
        return;
    }

    char addressText[IPADDR_STRLEN_MAX];
    ipaddr_ntoa_r(&lookup.address, addressText, sizeof(addressText));
    Serial.print("[TIME] probe: address ");
    Serial.println(addressText);

    IPAddress address;
    if (!address.fromString(addressText)) {
        Serial.println("[TIME] probe: could not use the resolved address");
        return;
    }

    WiFiUDP udp;
    if (!udp.begin(0)) {
        Serial.println("[TIME] probe: could not open a local UDP socket");
        return;
    }

    uint8_t request[NTP_PACKET_SIZE] = {0};
    // LI = 0, version = 3, mode = 3 (client).
    request[0] = 0x1B;

    bool sent = false;
    if (udp.beginPacket(address, NTP_PORT)) {
        udp.write(request, NTP_PACKET_SIZE);
        sent = udp.endPacket() == 1;
    }
    if (!sent) {
        udp.stop();
        Serial.println("[TIME] probe: could not send to UDP 123");
        return;
    }

    const unsigned long deadline = millis() + NTP_PROBE_TIMEOUT_MS;
    while (millis() < deadline) {
        if (udp.parsePacket() >= static_cast<int>(NTP_PACKET_SIZE)) {
            uint8_t reply[NTP_PACKET_SIZE];
            if (udp.read(reply, NTP_PACKET_SIZE) ==
                static_cast<int>(NTP_PACKET_SIZE)) {
                const time_t epoch =
                    static_cast<time_t>(transmitTimestamp(reply)) -
                    NTP_UNIX_OFFSET;
                udp.stop();

                char buffer[32];
                snprintf(buffer, sizeof(buffer), "%lld",
                         static_cast<long long>(epoch));
                Serial.print("[TIME] probe: UDP 123 reply, server epoch ");
                Serial.println(buffer);
                Serial.println(
                    "[TIME] probe: SNTP is reachable; the clock should sync "
                    "on the next retry");
                return;
            }
        }
        delay(20);
    }
    udp.stop();

    Serial.print("[TIME] probe: no UDP 123 reply within ");
    Serial.print(NTP_PROBE_TIMEOUT_MS);
    Serial.println(" ms");
    Serial.println(
        "[TIME] probe: 123/udp is blocked or the server is not an NTP server");
}

}  // namespace timeSync
