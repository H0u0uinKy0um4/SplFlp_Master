#include "cert/CertAuthority.h"

#include <Arduino.h>
#include <array>
#include <cctype>
#include <cstring>
#include <ctime>

#include <mbedtls/asn1.h>
#include <mbedtls/ecp.h>
#include <mbedtls/md.h>
#include <mbedtls/platform_util.h>
#include <mbedtls/pk.h>
#include <mbedtls/x509.h>
#include <mbedtls/x509_crt.h>
#include <mbedtls/x509_csr.h>

#include "device/DeviceConfig.h"
#include "network/MqttServerConfig.h"
#include "ota/Sha256.h"
#include "time/TimeSync.h"

namespace certAuthority {
bool parseHost(const String& text, Host& host);
}  // namespace certAuthority

namespace {

constexpr char CA_SUBJECT[] = "CN=SplitFlap MQTT CA";
constexpr size_t PEM_BUFFER_SIZE = 4096;
constexpr size_t MAX_SAN_HOSTS = 8;

unsigned char pemBuffer[PEM_BUFFER_SIZE] = {};
mbedtls_pk_context caKey;
bool caKeyReady = false;
// The public CA is kept in RAM until a signing succeeds. If a window expires
// unused there is nothing to reissue, so a new 'cert serve' can simply replace
// it; after success the CA is committed to NVS and requires 'cert reset'.
String pendingCaPem;
String pendingCaFingerprint;

int rng(void*, unsigned char* buffer, size_t length) {
    for (size_t i = 0; i < length; i++) {
        buffer[i] = static_cast<unsigned char>(esp_random() & 0xFF);
    }
    return 0;
}

bool parseIpv4(const String& text, uint8_t out[4]) {
    int start = 0;
    for (int part = 0; part < 4; part++) {
        const int dot = text.indexOf('.', start);
        const int end = dot < 0 ? text.length() : dot;
        if (end <= start) return false;

        int value = 0;
        for (int i = start; i < end; i++) {
            const char c = text[i];
            if (c < '0' || c > '9') return false;
            value = value * 10 + (c - '0');
            if (value > 255) return false;
        }
        out[part] = static_cast<uint8_t>(value);
        if (dot < 0) return part == 3;
        start = dot + 1;
    }
    return false;
}

bool iequals(const String& a, const String& b) {
    if (a.length() != b.length()) return false;
    for (int i = 0; i < a.length(); i++) {
        const char ca = a[i];
        const char cb = b[i];
        if (tolower(static_cast<unsigned char>(ca)) !=
            tolower(static_cast<unsigned char>(cb))) {
            return false;
        }
    }
    return true;
}

String asn1Time(time_t value) {
    struct tm utc = {};
    gmtime_r(&value, &utc);
    char buffer[16] = {};
    strftime(buffer, sizeof(buffer), "%Y%m%d%H%M%SZ", &utc);
    return String(buffer);
}

String fingerprintOf(const String& pem) {
    sf::Sha256 sha;
    sha.update(reinterpret_cast<const uint8_t*>(pem.c_str()), pem.length());
    uint8_t digest[32] = {};
    sha.digest(digest);
    char hex[65] = {};
    sha.hex(hex);
    return String("sha256:") + hex;
}

bool setSerial(mbedtls_x509write_cert& cert) {
    uint8_t serial[16] = {};
    for (size_t i = 0; i < sizeof(serial); i++) {
        serial[i] = static_cast<uint8_t>(esp_random() & 0xFF);
    }
    serial[0] &= 0x7F;  // positive DER INTEGER
    return mbedtls_x509write_crt_set_serial_raw(&cert, serial, sizeof(serial)) == 0;
}

void destroyCaKey() {
    mbedtls_pk_free(&caKey);
    mbedtls_platform_zeroize(&caKey, sizeof(caKey));
    mbedtls_pk_init(&caKey);
    caKeyReady = false;
}

bool generateCa(String& error) {
    if (!timeSync::synced()) {
        error = "clock is not synced; wait for NTP or use 'time set'";
        return false;
    }

    const int setupResult =
        mbedtls_pk_setup(&caKey, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY));
    if (setupResult != 0) {
        error = "could not initialize CA key";
        return false;
    }
    if (mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(caKey),
                            rng, nullptr) != 0) {
        error = "could not generate CA key";
        destroyCaKey();
        return false;
    }

    mbedtls_x509write_cert cert;
    mbedtls_x509write_crt_init(&cert);
    mbedtls_x509write_crt_set_version(&cert, MBEDTLS_X509_CRT_VERSION_3);

    const time_t now = time(nullptr);
    const String notBefore = asn1Time(now - 3600);
    const String notAfter = asn1Time(now + 10LL * 365 * 24 * 3600);

    bool ok = setSerial(cert) &&
              mbedtls_x509write_crt_set_validity(
                  &cert, notBefore.c_str(), notAfter.c_str()) == 0 &&
              mbedtls_x509write_crt_set_issuer_name(&cert, CA_SUBJECT) == 0 &&
              mbedtls_x509write_crt_set_subject_name(&cert, CA_SUBJECT) == 0 &&
              mbedtls_x509write_crt_set_basic_constraints(&cert, 1, 0) == 0 &&
              mbedtls_x509write_crt_set_key_usage(
                  &cert, MBEDTLS_X509_KU_KEY_CERT_SIGN |
                             MBEDTLS_X509_KU_CRL_SIGN) == 0;

    if (ok) {
        mbedtls_x509write_crt_set_subject_key(&cert, &caKey);
        mbedtls_x509write_crt_set_issuer_key(&cert, &caKey);
        mbedtls_x509write_crt_set_md_alg(&cert, MBEDTLS_MD_SHA256);
        ok = mbedtls_x509write_crt_set_subject_key_identifier(&cert) == 0 &&
             mbedtls_x509write_crt_set_authority_key_identifier(&cert) == 0;
    }

    int written = -1;
    if (ok) {
        written = mbedtls_x509write_crt_pem(&cert, pemBuffer, sizeof(pemBuffer),
                                            rng, nullptr);
    }
    mbedtls_x509write_crt_free(&cert);

    if (written <= 0) {
        error = "could not encode CA certificate";
        destroyCaKey();
        return false;
    }

    pendingCaPem = String(reinterpret_cast<char*>(pemBuffer));
    pendingCaFingerprint = fingerprintOf(pendingCaPem);
    caKeyReady = true;
    return true;
}

bool configuredHostCovered(const std::vector<certAuthority::Host>& hosts) {
    certAuthority::Host configured;
    if (!certAuthority::parseHost(mqttServerConfig::host(), configured)) return false;

    for (const certAuthority::Host& host : hosts) {
        if (host.type != configured.type) continue;
        if (host.type == certAuthority::Host::Type::Dns) {
            if (iequals(host.value, configured.value)) return true;
        } else {
            if (memcmp(host.ip, configured.ip, sizeof(configured.ip)) == 0) return true;
        }
    }
    return false;
}

}  // namespace

namespace certAuthority {

bool parseHost(const String& text, Host& host) {
    if (parseIpv4(text, host.ip)) {
        host.type = Host::Type::Ip;
        host.value = text;
        return true;
    }
    if (!mqttServerConfig::isValidHost(text)) return false;
    host.type = Host::Type::Dns;
    host.value = text;
    return true;
}

void begin() {
    mbedtls_pk_init(&caKey);
    caKeyReady = false;
}

bool hasCaCert() {
    return deviceConfig::hasCaCert() || pendingCaPem.length() > 0;
}

bool hasCaKey() {
    return caKeyReady;
}

String caCertPem() {
    if (deviceConfig::hasCaCert()) return deviceConfig::caCertPem();
    return pendingCaPem;
}

String caFingerprint() {
    if (deviceConfig::hasCaCert()) return deviceConfig::caFingerprint();
    return pendingCaFingerprint;
}

bool ensureCaKey(String& error) {
    if (caKeyReady) return true;
    if (deviceConfig::hasCaCert()) {
        error = "CA key was already wiped; run 'cert reset' first";
        return false;
    }
    // An expired or stopped window leaves no committed trust anchor, so it is
    // safe to replace the unused CA on the next attempt.
    pendingCaPem = "";
    pendingCaFingerprint = "";
    return generateCa(error);
}

bool sign(const String& csrPem, const std::vector<Host>& hosts,
          String& certPem, String& fingerprint, String& error) {
    if (!caKeyReady) {
        error = "CA key is not available; run 'cert serve' again";
        return false;
    }
    if (hosts.empty() || hosts.size() > MAX_SAN_HOSTS) {
        error = "expected 1 to 8 SAN hosts";
        return false;
    }
    if (!configuredHostCovered(hosts)) {
        error = "SANs must include the configured MQTT host " +
                String(mqttServerConfig::host());
        return false;
    }
    if (!timeSync::synced()) {
        error = "clock is not synced; wait for NTP or use 'time set'";
        return false;
    }

    mbedtls_x509_csr csr;
    mbedtls_x509_csr_init(&csr);
    const int parseResult = mbedtls_x509_csr_parse(
        &csr, reinterpret_cast<const unsigned char*>(csrPem.c_str()),
        csrPem.length());
    if (parseResult != 0) {
        mbedtls_x509_csr_free(&csr);
        error = "invalid certificate signing request";
        return false;
    }

    std::vector<String> dnsNames;
    std::vector<std::array<uint8_t, 4>> ipBytes;
    std::vector<mbedtls_x509_san_list> sanNodes;
    dnsNames.reserve(hosts.size());
    ipBytes.reserve(hosts.size());
    sanNodes.resize(hosts.size());

    for (size_t i = 0; i < hosts.size(); i++) {
        mbedtls_x509_san_list& node = sanNodes[i];
        node.next = nullptr;
        node.node.type = hosts[i].type == Host::Type::Dns
                             ? MBEDTLS_X509_SAN_DNS_NAME
                             : MBEDTLS_X509_SAN_IP_ADDRESS;
        if (hosts[i].type == Host::Type::Dns) {
            dnsNames.push_back(hosts[i].value);
            node.node.san.unstructured_name.tag = MBEDTLS_ASN1_IA5_STRING;
            node.node.san.unstructured_name.len = dnsNames.back().length();
            node.node.san.unstructured_name.p =
                reinterpret_cast<unsigned char*>(
                    const_cast<char*>(dnsNames.back().c_str()));
        } else {
            std::array<uint8_t, 4> bytes = {};
            memcpy(bytes.data(), hosts[i].ip, sizeof(bytes));
            ipBytes.push_back(bytes);
            node.node.san.unstructured_name.tag = MBEDTLS_ASN1_OCTET_STRING;
            node.node.san.unstructured_name.len = bytes.size();
            node.node.san.unstructured_name.p = ipBytes.back().data();
        }
    }
    for (size_t i = 0; i + 1 < sanNodes.size(); i++) {
        sanNodes[i].next = &sanNodes[i + 1];
    }

    mbedtls_x509write_cert cert;
    mbedtls_x509write_crt_init(&cert);
    mbedtls_x509write_crt_set_version(&cert, MBEDTLS_X509_CRT_VERSION_3);

    const time_t now = time(nullptr);
    const String notBefore = asn1Time(now - 3600);
    const String notAfter = asn1Time(now + 825LL * 24 * 3600);

    char subject[256] = {};
    mbedtls_x509_dn_gets(subject, sizeof(subject), &csr.subject);

    bool ok = setSerial(cert) &&
              mbedtls_x509write_crt_set_validity(
                  &cert, notBefore.c_str(), notAfter.c_str()) == 0 &&
              mbedtls_x509write_crt_set_issuer_name(&cert, CA_SUBJECT) == 0 &&
              mbedtls_x509write_crt_set_subject_name(&cert, subject) == 0 &&
              mbedtls_x509write_crt_set_basic_constraints(&cert, 0, -1) == 0 &&
              mbedtls_x509write_crt_set_key_usage(
                  &cert, MBEDTLS_X509_KU_DIGITAL_SIGNATURE) == 0 &&
              mbedtls_x509write_crt_set_subject_alternative_name(
                  &cert, sanNodes.data()) == 0;

    if (ok) {
        mbedtls_x509write_crt_set_subject_key(&cert, &csr.pk);
        mbedtls_x509write_crt_set_issuer_key(&cert, &caKey);
        mbedtls_x509write_crt_set_md_alg(&cert, MBEDTLS_MD_SHA256);
        ok = mbedtls_x509write_crt_set_subject_key_identifier(&cert) == 0 &&
             mbedtls_x509write_crt_set_authority_key_identifier(&cert) == 0;
    }

    int written = -1;
    if (ok) {
        written = mbedtls_x509write_crt_pem(&cert, pemBuffer, sizeof(pemBuffer),
                                            rng, nullptr);
    }
    mbedtls_x509write_crt_free(&cert);
    mbedtls_x509_csr_free(&csr);

    if (written <= 0) {
        error = "could not encode signed certificate";
        return false;
    }

    if (pendingCaPem.length() == 0) {
        error = "device CA is missing; run 'cert serve' again";
        return false;
    }
    if (!deviceConfig::setCaCert(pendingCaPem, pendingCaFingerprint)) {
        error = "CA certificate is too large to store";
        destroyCaKey();
        return false;
    }

    certPem = String(reinterpret_cast<char*>(pemBuffer));
    fingerprint = fingerprintOf(certPem);
    return true;
}

void wipeCaKey() {
    if (!caKeyReady && pendingCaPem.length() == 0) return;
    destroyCaKey();
    pendingCaPem = "";
    pendingCaFingerprint = "";
}

void reset() {
    wipeCaKey();
    deviceConfig::clearCaCert();
}

}  // namespace certAuthority
