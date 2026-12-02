# ADR-0007: Keep one shared CA in the HAOS add-on

Status: Accepted (2026-12-02)

## Context

ADR-0006 made every master generate its own CA and sign one broker certificate.
That works for one device but breaks down with several: Mosquitto serves one
certificate per listener, so each new signature would invalidate the trust
anchor stored on earlier devices. It also required a token endpoint, CSR
validation, a clock gate for signing and careful key wiping — too much machinery
for a non-technical setup.

## Decision

- One ECDSA P-256 CA is generated and retained by the HAOS add-on. Its private
  key stays in `/ssl/splitflap/ca.key`; it is never sent to a device.
- The add-on generates the broker key and certificate locally, signs with the
  shared CA, and installs both in a dedicated 8883 TLS listener.
- Every master receives only the public CA certificate through the USB console
  (`ca set`) and stores it in NVS as the TLS trust anchor.
- Device-side CA generation, CSR signing, the port 81 token endpoint and the
  one-time signing window are removed.
- SNTP and the persisted clock remain: the TLS handshake still needs a valid
  clock even though signing no longer happens on the device.

This supersedes ADR-0006. Verified TLS policy from ADR-0003 is unchanged: no
`setInsecure()` and no plaintext fallback.

## Consequences

- The same public CA works on every master; reissuing the broker certificate
  does not require touching devices. Rotating the CA does.
- The CA private key is now long-lived in HAOS instead of being wiped after one
  use. File permissions and backup policy become the trust boundary.
- Provisioning is simpler: one USB paste instead of a token, CSR POST and key
  wipe. The device holds no signing key at all.
