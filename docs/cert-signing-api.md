# Device certificate-signing API v1

The master exposes a one-time HTTP endpoint while `cert serve` is active. It is
used by the Home Assistant `splitflap_mqtt_tls` add-on to obtain a broker
certificate signed by the device's private CA. The endpoint is plain HTTP on the
trusted LAN: the token limits who may sign, but it is not a substitute for
network isolation. TLS policy for MQTT itself is unchanged and fails closed.

This document is the v1 contract used by add-on 1.0.0.

## Opening a signing window

```text
cert serve
```

Preconditions: WiFi is connected, the clock is synced (`time`), and no CA from
an earlier successful signing is still committed. On success the console prints
the device URL, a token, and the remaining window:

```text
[CERT] one-time signing window open for 10 minutes
[CERT] device: 10.0.1.46
[CERT] token: 4F2A-9C1B
```

`cert status` shows the CA fingerprint, whether the private key is still in
memory, and the remaining seconds. `cert stop` closes the window early. A window
that expires or is stopped before a successful signing can be reopened with
another `cert serve`; no reset is needed.

The master generates an ECDSA P-256 CA in RAM. Its public certificate is held
only for this window until a signing succeeds.

## Request

```http
POST http://<device-ip>:81/cert/sign?token=<TOKEN>
Content-Type: application/json
```

```json
{
  "csr": "-----BEGIN CERTIFICATE REQUEST-----\n...\n-----END CERTIFICATE REQUEST-----\n",
  "hosts": ["homeassistant.local", "10.0.1.46"]
}
```

| Field | Type | Meaning |
| --- | --- | --- |
| `csr` | string | PEM certificate signing request for the broker private key |
| `hosts` | string array | 1-8 SAN values for the broker certificate |

Each host is either a dotted IPv4 address or a DNS/mDNS name. Do not include a
scheme, port, path, or wildcard. The configured MQTT host must appear in
`hosts` with the same type; for DNS names comparison is case-insensitive. The
add-on owns the broker private key and never sends it to the device.

## Success response

HTTP 200 with `Content-Type: application/json`:

```json
{
  "api": 1,
  "cert": "-----BEGIN CERTIFICATE-----\n...\n-----END CERTIFICATE-----\n",
  "ca": "-----BEGIN CERTIFICATE-----\n...\n-----END CERTIFICATE-----\n",
  "fingerprint": "sha256:<64 lowercase hex chars>"
}
```

| Field | Meaning |
| --- | --- |
| `api` | Contract version; always `1` |
| `cert` | PEM broker certificate signed by the device CA, valid 825 days |
| `ca` | PEM public device CA certificate |
| `fingerprint` | SHA-256 of the returned `cert` PEM text, informational only |

The add-on must verify that `cert` has the public key from the CSR, is signed by
`ca`, and has SANs covering the broker host. The fingerprint is displayed for
confirmation; it is not an authorization proof, because the response travels
over plain HTTP.

Side effects of a successful response:

- the token is consumed and the endpoint closes immediately;
- the CA private key is wiped and the public CA is committed to NVS;
- the master applies the new CA to the MQTT TLS client without dropping WiFi;
- `cert status` shows `CA certificate: present` and `CA private key: wiped`.

Install `cert` followed by `ca` as the broker certificate chain, with the broker
private key kept local to the add-on. To sign again after success, run
`cert reset` on the master and reinstall the new certificate in HAOS; the old
certificate is no longer trusted because its CA is removed.

## Errors

Errors use the same envelope:

```json
{"api": 1, "error": "invalid token"}
```

| Status | `error` | Meaning |
| --- | --- | --- |
| 400 | `invalid JSON body` | Body was not a JSON object |
| 400 | `missing certificate signing request` | `csr` was absent or not PEM |
| 400 | `invalid certificate signing request` | PEM could not be parsed |
| 400 | `missing hosts array` | `hosts` was absent or empty |
| 400 | `invalid SAN host: <name>` | A host had an unsupported form |
| 400 | `expected 1 to 8 SAN hosts` | Too few or too many hosts |
| 400 | `SANs must include the configured MQTT host <host>` | Configured broker endpoint was not covered |
| 400 | `could not encode signed certificate` | Device could not produce the PEM |
| 403 | `invalid token` | Token missing or wrong |
| 403 | `token expired; run 'cert serve' again` | Ten-minute window elapsed |
| 404 | `not found` | Wrong path or method |
| 503 | `signing window is closed` | No window is open |
| 503 | `CA key was already wiped; run 'cert reset' first` | Reissuance after a previous success |
| 503 | `clock is not synced; wait for NTP or use 'time set'` | Certificate dates cannot be checked |
