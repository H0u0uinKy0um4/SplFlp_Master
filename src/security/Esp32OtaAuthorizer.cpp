#include "security/Esp32OtaAuthorizer.h"

#include <esp_system.h>
#include <WebSerialConsole.h>

#include "Version.h"
#include "security/HmacSha256.h"

namespace {

constexpr char PREF_NAMESPACE[] = "splitflap";
constexpr char KEY_PAIRING[] = "pairKey";
constexpr char KEY_PAIRED[] = "paired";
constexpr char KEY_MIN_VERSION[] = "minVersion";

}  // namespace

Esp32OtaAuthorizer esp32OtaAuthorizer;

void Esp32OtaAuthorizer::generateKey() {
    for (size_t i = 0; i < sizeof(key_); i++) {
        key_[i] = (uint8_t)(esp_random() & 0xFF);
    }
}

void Esp32OtaAuthorizer::generateChallenge() {
    uint8_t bytes[16];
    for (size_t i = 0; i < sizeof(bytes); i++) {
        bytes[i] = (uint8_t)(esp_random() & 0xFF);
    }
    sf::bytesToHex(bytes, sizeof(bytes), challenge_);
}

void Esp32OtaAuthorizer::printSecret() {
    char hex[65];
    sf::bytesToHex(key_, sizeof(key_), hex);

    // WebSerial writes to both the hardware UART and connected browsers, and
    // keeps the lines in scrollback for consoles opened later.
    WebSerial.println();
    WebSerial.println("[Pairing] SplitFlap master");
    WebSerial.print("[Pairing] secret: ");
    WebSerial.println(hex);
    WebSerial.println(
        "[Pairing] WARNING: the browser console is unauthenticated. Do not "
        "share this secret.");
    WebSerial.println(
        "[Pairing] Enter this secret in the SplitFlap OS integration. Send "
        "'!pair' to rotate it.");
}

bool Esp32OtaAuthorizer::isHex(const String& text, int length) const {
    if (text.length() != length) return false;
    for (int i = 0; i < length; i++) {
        const char c = text[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
              (c >= 'A' && c <= 'F'))) {
            return false;
        }
    }
    return true;
}

void Esp32OtaAuthorizer::begin() {
    prefs_.begin(PREF_NAMESPACE, false);

    if (prefs_.getBytes(KEY_PAIRING, key_, sizeof(key_)) != sizeof(key_)) {
        generateKey();
        prefs_.putBytes(KEY_PAIRING, key_, sizeof(key_));
        paired_ = false;
        minVersion_ = MASTER_VERSION;
        prefs_.putBool(KEY_PAIRED, false);
        prefs_.putString(KEY_MIN_VERSION, minVersion_);
        printSecret();
    } else {
        paired_ = prefs_.getBool(KEY_PAIRED, false);
        minVersion_ = prefs_.getString(KEY_MIN_VERSION, MASTER_VERSION);
        if (minVersion_.length() == 0) minVersion_ = MASTER_VERSION;
    }
    generateChallenge();
}

void Esp32OtaAuthorizer::rotate() {
    generateKey();
    prefs_.putBytes(KEY_PAIRING, key_, sizeof(key_));
    paired_ = false;
    prefs_.putBool(KEY_PAIRED, false);
    generateChallenge();
    printSecret();
}

bool Esp32OtaAuthorizer::authorizeBegin(JsonObject command, String& error) {
    const String challenge = command["challenge"] | "";
    const String version = command["version"] | "";
    const String sha256 = command["sha256"] | "";
    const String auth = command["auth"] | "";
    const long long size = command["size"] | -1;

    if (!isHex(challenge, 32) ||
        !sf::hexStringEquals(challenge_, challenge.c_str(), 32)) {
        error = "master firmware challenge mismatch";
        return false;
    }
    if (!isHex(sha256, 64)) {
        error = "begin requires sha256 as 64 hex characters";
        return false;
    }
    if (!isHex(auth, 64)) {
        error = "begin requires auth as 64 hex characters";
        return false;
    }
    if (size <= 0 || size > 0xFFFFFFFFLL) {
        error = "begin requires a positive 32-bit image size";
        return false;
    }

    uint32_t parts[4] = {};
    if (!parseMasterVersion(version, parts)) {
        error = "begin requires a version of the form bus.mqtt.release.release";
        return false;
    }
    if (compareMasterVersions(version, minVersion_) < 0) {
        error = "firmware version is older than the last accepted image";
        return false;
    }

    const String message = masterOtaAuthMessage(
        challenge, version, (uint32_t)size, sha256);
    char expected[65];
    sf::hmacSha256Hex(key_, sizeof(key_),
                      reinterpret_cast<const uint8_t*>(message.c_str()),
                      (size_t)message.length(), expected);
    if (!sf::hexDigestEquals(expected, auth.c_str())) {
        error = "master firmware authorization failed";
        return false;
    }

    if (!paired_) {
        paired_ = true;
        prefs_.putBool(KEY_PAIRED, true);
    }
    return true;
}

void Esp32OtaAuthorizer::recordAcceptedVersion(const char* version) {
    if (version == nullptr || version[0] == '\0') return;
    minVersion_ = version;
    prefs_.putString(KEY_MIN_VERSION, minVersion_);
}
