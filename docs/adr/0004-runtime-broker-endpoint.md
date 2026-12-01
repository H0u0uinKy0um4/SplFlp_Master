# ADR-0004: Provision the broker endpoint at runtime

Status: Accepted (2026-11-30)

## Context

`MQTT_HOST` and `MQTT_PORT` were compile-time constants in `secrets.h`. The
broker normally runs on the Home Assistant machine, whose LAN address can move
(DHCP, a replaced host, a second installation). A hardcoded address makes the
image site-specific and fails as `rc=-2` with no in-field way to correct it.
The serial console and the browser console already share one command path and
are available whenever WiFi is up, so they can carry provisioning commands.
ADR-0003 still requires the TLS certificate to match the address that is used.

## Decision

- Keep `MQTT_HOST`/`MQTT_PORT` as the default **Broker Endpoint**.
- Store an optional override in NVS and load it in `mqttServerConfig::begin()`.
- Accept the override from the console with `mqtt <host> [port]`,
  `mqtt <host>:<port>`, `mqtt` (show) and `mqtt reset` (drop the override).
- The host may be an IPv4 address or a DNS/mDNS name; the port defaults to the
  current value when omitted.
- Apply a change by disconnecting, calling `PubSubClient::setServer()` with the
  module-owned host buffer, and reconnecting on the next loop pass.
- Keep the CA certificate compile-time. An override that is not covered by the
  broker certificate will fail verification rather than downgrade.

## Consequences

- One firmware image can be provisioned for any Home Assistant host without a
  rebuild; a mistyped address is recoverable with `mqtt reset` over WiFi.
- The browser console is unauthenticated, so anyone on the LAN can repoint the
  broker. This is the same trust level as the other console commands; firmware
  writes remain protected by the pairing HMAC and SHA-256 check.
- The configured name must still appear in the broker certificate CN/SAN. Using
  a DNS/mDNS name avoids reissuing certificates when the address changes.
