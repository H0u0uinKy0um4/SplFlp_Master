# ADR-0003: Encrypt the MQTT transport with certificate-verified TLS

Status: Accepted (2026-11-30)

## Context

ADR-0002 proves that Home Assistant owns a per-device pairing key before it can
start a master firmware update. HMAC-SHA256 authenticates and integrity-checks
the `begin` command, and the final SHA-256 check protects the image, but neither
mechanism hides the payload. MQTT status, display commands and base64 firmware
chunks were still visible to anyone who could observe the broker connection.

## Decision

- Use `WiFiClientSecure` for the MQTT transport and connect to the broker on
  port 8883 by default.
- Require a broker CA certificate in `MQTT_CA_CERT` from `include/secrets.h`.
  The firmware calls `setCACert()` and never calls `setInsecure()`; a missing CA
  makes `connect()` fail, so the device does not silently downgrade to
  plaintext.
- `MQTT_HOST` must match the broker certificate CN/SAN. `MQTT_PORT` is read from
  `secrets.h`, defaulting to 8883 when unset or invalid.
- `SPLFLAP_MQTT_TLS=0` remains a visible, explicit opt-out for isolated lab
  setups. The shipped build flag sets it to `1`.
- Keep HMAC pairing and SHA-256 verification above the transport. TLS protects
  the channel; HMAC and anti-rollback decide who may write firmware.

## Consequences

- Status, commands and firmware chunks are encrypted in transit, and the ESP32
  authenticates the broker certificate.
- The broker CA and hostname must be provisioned before the master can connect.
  `include/secrets.example.h` documents the required fields; real credentials
  stay in the gitignored `include/secrets.h`.
- This secures the ESP32-to-broker leg. Home Assistant must also connect to the
  same broker over TLS if the local network is not trusted end to end.
- TLS increases flash/RAM use and handshake time; the two 1.875 MB application
  slots still leave room for the paired OTA image.
