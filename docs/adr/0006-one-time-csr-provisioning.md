# ADR-0006: Sign broker certificates with a one-time device CA

Status: Superseded by ADR-0007 (2026-12-02)

## Context

ADR-0003 requires certificate-verified MQTT but expects the broker CA to be
baked into `secrets.h`. That is a developer workflow, not a one-click Home
Assistant OS setup: a non-technical user should flash once, provision over USB,
and let the firmware and an add-on agree on trust without editing headers or
copying private keys.

The trusted sequence needs a CA owner. If the add-on owns the CA, the master
must be given its public certificate out of band. If the master generates the
broker private key, that key must be transported to HAOS. Both alternatives
move a private key across a channel the user does not understand.

## Decision

- The master generates an ECDSA P-256 CA for one provisioning attempt. The CA
  private key exists only in RAM; the public certificate is committed to NVS
  only after a successful signing.
- The HAOS add-on generates the broker private key and CSR locally, submits the
  CSR over a ten-minute, one-time token endpoint on port 81, and installs the
  returned broker certificate plus CA chain for Mosquitto.
- A successful signing consumes the token, wipes the CA key, and closes the
  endpoint. The master applies the public CA to its MQTT TLS client. Reissuance
  requires `cert reset` and reinstalling the certificate in HAOS.
- SANs must include the configured **Broker Endpoint**. Signing is refused
  until the clock is synced, because mbedTLS validates certificate dates.

This extends ADR-0003 by changing where the CA comes from, not the TLS policy:
there is still no `setInsecure()` and no plaintext fallback.

## Consequences

- No private key crosses between the device and HAOS. The device holds the CA
  key briefly; the add-on holds the broker key permanently.
- An unused signing window is safe to reopen; only a completed provisioning
  creates a stored trust anchor that needs explicit reset.
- The signing endpoint is plain HTTP on the trusted LAN and accepts a short-lived
  capability token. The add-on must still verify the returned certificate
  cryptographically before installing it.
- LAN access to the console can disrupt provisioning (`cert stop`, `cert reset`)
  but cannot make the device accept an untrusted broker certificate.
