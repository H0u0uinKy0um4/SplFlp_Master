# ADR-0005: Provision WiFi and MQTT credentials at runtime

Status: Accepted (2026-12-01)

## Context

WiFi SSID/password and MQTT user/password were compile-time constants in
`secrets.h`. That works for a developer build but not for a prebuilt image
flashed by a non-technical user: every network or Home Assistant change would
require PlatformIO and a rebuild. ADR-0004 already made the broker endpoint
runtime-selectable, but credentials were still baked in.

The console library bridges USB serial and browser input into one command path
and already has a `pause()` facility that suppresses output and scrollback.
That makes a serial wizard possible without a new HTTP setup page.

## Decision

- Add `DeviceConfig`, an NVS-backed store for WiFi SSID/password and MQTT
  user/password. `secrets.h` remains the fallback for fields that were never
  provisioned.
- Add the `setup` wizard to the console. It prompts for all fields, hides
  password input by pausing console echo and printing asterisks only to USB,
  validates everything before the first NVS write, then applies the new values
  by reconnecting WiFi and MQTT.
- Keep provisioning USB-only. The browser console shares the same RX path as
  USB, so the wizard refuses to start, and cancels immediately, if a browser
  client is attached.
- Keep the existing broker endpoint override from ADR-0004, but validate it in
  the wizard along with the credentials so a failed save cannot leave a
  half-provisioned device.
- Disable host-side local echo in `platformio.ini`; the firmware echoes all
  non-secret input itself, and terminal echo would leak passwords.
- Provide `setup show` and `setup reset` for recovery.

## Consequences

- A prebuilt image can be flashed once and provisioned in the field from USB
  serial. LAN clients cannot hijack the wizard.
- NVS is not encrypted. WiFi and MQTT secrets are stored in plaintext on flash,
  the same trust level as the existing pairing key. Physical/device access is
  the trust boundary.
- Secret input is protected from browser scrollback, but a terminal program
  with its own local echo must be configured with echo off; documentation says
  so explicitly.
- This ADR does not change TLS policy: the transport remains certificate-
  verified and fails closed when no CA is available.
