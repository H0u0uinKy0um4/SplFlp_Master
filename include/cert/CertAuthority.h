#pragma once

#include <Arduino.h>
#include <vector>

// Device-owned private CA used to sign the broker certificate requested by the
// HAOS helper app. The CA private key exists only in RAM for one signing. The
// public CA is kept in RAM while a window is open and committed to DeviceConfig
// only after a successful signing, so an unused window can be reopened safely.
namespace certAuthority {

struct Host {
    enum class Type { Dns, Ip } type = Type::Dns;
    String value;                 // DNS name, or dotted IPv4 for display
    uint8_t ip[4] = {};           // set when type == Ip
};

void begin();

bool parseHost(const String& text, Host& host);

// True for a committed CA or one generated for the current signing window.
bool hasCaCert();
bool hasCaKey();
String caCertPem();
String caFingerprint();

// Generates a fresh CA if no window CA exists. Returns false when a committed
// CA from an earlier success has no key; the caller must reset first.
bool ensureCaKey(String& error);

// Signs a CSR with the device CA and the supplied SAN hosts. Requires the
// configured MQTT host to be present. On success commits the public CA to
// DeviceConfig so the caller can install it in the broker and TLS can verify.
bool sign(const String& csrPem, const std::vector<Host>& hosts,
          String& certPem, String& fingerprint, String& error);

// Destroys the in-RAM CA private key and discards any uncommitted public CA.
void wipeCaKey();

// Removes the stored CA certificate and any in-RAM key or pending CA.
void reset();

}  // namespace certAuthority
