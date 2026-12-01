#include "device/DeviceConfig.h"

#include <Preferences.h>
#include "secrets.h"

namespace {

constexpr char PREF_NAMESPACE[] = "splitflap";

constexpr char KEY_WIFI_SET[] = "wifiSet";
constexpr char KEY_WIFI_SSID[] = "wifiSsid";
constexpr char KEY_WIFI_PASSWORD[] = "wifiPass";
constexpr char KEY_MQTT_CREDS_SET[] = "mqttCredsSet";
constexpr char KEY_MQTT_USER[] = "mqttUser";
constexpr char KEY_MQTT_PASSWORD[] = "mqttPass";
constexpr char KEY_CA_CERT[] = "caCert";
constexpr char KEY_CA_FINGERPRINT[] = "caFingerprint";

Preferences prefs;

String currentWifiSsid;
String currentWifiPassword;
String currentMqttUser;
String currentMqttPassword;
String currentCaCert;
String currentCaFingerprint;
bool wifiOverride = false;
bool mqttCredentialsOverride = false;

void useWifiDefaults() {
    currentWifiSsid = WIFI_SSID;
    currentWifiPassword = WIFI_PASSWORD;
    wifiOverride = false;
}

void useMqttCredentialDefaults() {
    currentMqttUser = MQTT_USER;
    currentMqttPassword = MQTT_PASSWORD;
    mqttCredentialsOverride = false;
}

}  // namespace

namespace deviceConfig {

void begin() {
    prefs.begin(PREF_NAMESPACE, false);

    useWifiDefaults();
    if (prefs.getBool(KEY_WIFI_SET, false)) {
        currentWifiSsid = prefs.getString(KEY_WIFI_SSID, "");
        currentWifiPassword = prefs.getString(KEY_WIFI_PASSWORD, "");
        wifiOverride = true;
    }

    useMqttCredentialDefaults();
    if (prefs.getBool(KEY_MQTT_CREDS_SET, false)) {
        currentMqttUser = prefs.getString(KEY_MQTT_USER, "");
        currentMqttPassword = prefs.getString(KEY_MQTT_PASSWORD, "");
        mqttCredentialsOverride = true;
    }

    currentCaCert = prefs.getString(KEY_CA_CERT, "");
    currentCaFingerprint = prefs.getString(KEY_CA_FINGERPRINT, "");
}

const String& wifiSsid() {
    return currentWifiSsid;
}

const String& wifiPassword() {
    return currentWifiPassword;
}

const String& mqttUser() {
    return currentMqttUser;
}

const String& mqttPassword() {
    return currentMqttPassword;
}

const String& caCertPem() {
    return currentCaCert;
}

const String& caFingerprint() {
    return currentCaFingerprint;
}

bool hasCaCert() {
    return currentCaCert.length() > 0;
}

bool isValidWifiSsid(const String& ssid) {
    return ssid.length() > 0 &&
           ssid.length() <= static_cast<int>(MAX_WIFI_SSID_LENGTH);
}

bool isValidWifiPassword(const String& password) {
    return password.length() <= static_cast<int>(MAX_WIFI_PASSWORD_LENGTH);
}

bool isValidMqttUser(const String& user) {
    return user.length() <= static_cast<int>(MAX_MQTT_USER_LENGTH);
}

bool isValidMqttPassword(const String& password) {
    return password.length() <= static_cast<int>(MAX_MQTT_PASSWORD_LENGTH);
}

bool setWifi(const String& ssid, const String& password) {
    if (!isValidWifiSsid(ssid) || !isValidWifiPassword(password)) return false;

    prefs.putBool(KEY_WIFI_SET, true);
    prefs.putString(KEY_WIFI_SSID, ssid);
    prefs.putString(KEY_WIFI_PASSWORD, password);

    currentWifiSsid = ssid;
    currentWifiPassword = password;
    wifiOverride = true;
    return true;
}

bool setMqttCredentials(const String& user, const String& password) {
    if (!isValidMqttUser(user) || !isValidMqttPassword(password)) return false;

    prefs.putBool(KEY_MQTT_CREDS_SET, true);
    prefs.putString(KEY_MQTT_USER, user);
    prefs.putString(KEY_MQTT_PASSWORD, password);

    currentMqttUser = user;
    currentMqttPassword = password;
    mqttCredentialsOverride = true;
    return true;
}

bool setCaCert(const String& pem, const String& fingerprint) {
    if (pem.length() == 0 || pem.length() > static_cast<int>(MAX_CA_CERT_LENGTH)) return false;
    if (fingerprint.length() == 0 || fingerprint.length() > static_cast<int>(MAX_FINGERPRINT_LENGTH)) return false;

    prefs.putString(KEY_CA_CERT, pem);
    prefs.putString(KEY_CA_FINGERPRINT, fingerprint);

    currentCaCert = pem;
    currentCaFingerprint = fingerprint;
    return true;
}

void clearWifi() {
    prefs.remove(KEY_WIFI_SET);
    prefs.remove(KEY_WIFI_SSID);
    prefs.remove(KEY_WIFI_PASSWORD);
    useWifiDefaults();
}

void clearMqttCredentials() {
    prefs.remove(KEY_MQTT_CREDS_SET);
    prefs.remove(KEY_MQTT_USER);
    prefs.remove(KEY_MQTT_PASSWORD);
    useMqttCredentialDefaults();
}

void clearCaCert() {
    prefs.remove(KEY_CA_CERT);
    prefs.remove(KEY_CA_FINGERPRINT);
    currentCaCert = "";
    currentCaFingerprint = "";
}

bool hasWifiOverride() {
    return wifiOverride;
}

bool hasMqttCredentialsOverride() {
    return mqttCredentialsOverride;
}

}  // namespace deviceConfig
