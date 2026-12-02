# Shared CA provisioning contract v1

The HAOS add-on owns one private CA and the Mosquitto broker private key. The
ESP32 only stores the public CA certificate so it can verify the broker over
certificate-verified TLS. There is no device-side signing API and no HTTP token.

This document is the v1 contract used by add-on 1.0.0.

## Add-on responsibilities

1. Generate one ECDSA P-256 CA once and keep its private key in
   `/ssl/splitflap/ca.key` (mode `600`).
2. Generate the broker private key in `/ssl/splitflap/broker.key` (mode `600`).
3. Create a broker certificate signed by that CA. Subject Alternative Names
   must include both the DNS/mDNS name and the IPv4 address clients use.
4. Write `/ssl/splitflap/broker.crt` (broker certificate followed by the CA
   certificate, mode `644`) and `/ssl/splitflap/ca.crt` (public CA, mode `644`).
5. Configure only a dedicated TLS listener on port 8883. Leave the existing
   1883 listener, users, ACLs and unrelated add-on options untouched.
6. Validate key/certificate pairing and the merged options before restarting
   `core_mosquitto` through the Supervisor API.
7. Show the public CA PEM in the ingress UI with a copy button and USB
   instructions.

The add-on does not need the device to be reachable over HTTP. The token
endpoint on port 81 has been removed.

## Device side

Paste the public CA once over USB:

```text
ca set
-----BEGIN CERTIFICATE-----
...
-----END CERTIFICATE-----
.
```

A single `.` line ends the paste; `Ctrl+C` cancels. The firmware validates the
PEM, stores it in NVS with a SHA-256 fingerprint, and applies it to the MQTT
TLS client.

```text
ca               show whether a CA is stored and its fingerprint
ca show          print the stored CA certificate
ca reset         forget the CA; MQTT fails closed until a new one is stored
```

The same public CA can be copied to any number of masters. Reissuing the broker
certificate in HAOS does not require changing the devices. Rotating the CA does.

## Clock

Certificate dates are checked by mbedTLS. SNTP starts when WiFi gets an address
and retries while unsynced. Where NTP is blocked:

```text
date +%s                 # on a PC
time set <epoch>         # on the device; persisted in NVS
time probe               # optional DNS/UDP 123 diagnostic
```

The clock is restored on boot from the last known value. NTP corrects it when
available. TLS stays blocked while no usable clock exists.

## Errors

The add-on must report plain errors for:

- a missing or malformed CA private key;
- a broker certificate/key mismatch;
- Supervisor option merge or restart failure;
- a TLS listener port already in use by another certificate;
- a CA rotation without re-pasting the public certificate on devices.

Private keys and the CA key must never appear in logs or browser scrollback.
