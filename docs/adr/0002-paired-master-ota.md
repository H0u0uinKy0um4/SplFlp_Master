# ADR-0002: Pair the master before accepting firmware commands

Status: Accepted (2026-11-30)

## Context

ADR-0001 made master self-update possible over MQTT, and the board also exposed
ArduinoOTA on port 3232 plus an unauthenticated web console. Neither path proved
that the sender owned the device:

- the MQTT `begin` command's `sha256` is chosen by the publisher, so it proves
  transfer integrity, not authenticity;
- ArduinoOTA used one short shared password compiled into the image;
- the web console accepted text that the main loop forwarded to the RS485 bus.

Anyone with broker access could flash arbitrary firmware, and anyone on the LAN
could try the ArduinoOTA password. The user requirement is that Home Assistant
is the only network client allowed to flash the master.

## Decision

- **Pairing key:** on the first boot the device generates 32 random bytes in
  NVS and prints them as hex through the web serial console: hardware USB serial
  and browser scrollback. It is never published to MQTT. Explicit `printsecret`
  and `!pair` commands show the key again; `!pair` rotates it while keeping the
  anti-rollback floor.
- **Challenge:** at boot the master generates a random 16-byte challenge and
  publishes it as `master_ota.challenge` in the retained status payload, with
  `master_ota.paired` as an additive status field.
- **Authorization:** a `begin` command must carry `challenge`, `version`,
  `size`, `sha256` and `auth`, where `auth` is
  `HMAC-SHA256(key, "sf-master-ota-v3\n" + challenge + "\n" + version +
  "\n" + size + "\n" + sha256)` in lowercase hex. The device compares in
  constant time and rejects the command before reserving an OTA slot.
- **Anti-rollback:** the NVS floor starts at the running version and is raised
  only after a verified image commits. A lower version is refused.
- **Transport:** MQTT uses certificate-verified TLS on port 8883. The broker CA
  is configured in `secrets.h`; an empty CA fails closed rather than falling
  back to plaintext. This encrypts status, commands and base64 firmware chunks
  in transit and authenticates the broker to the device.
- **Interfaces:** ArduinoOTA is removed from the firmware. The web serial
  console remains for debugging and is also where the pairing secret is shown.
  An unauthenticated LAN client can therefore see the key at first boot or by
  sending `printsecret`, and can rotate it with `!pair`. This is an accepted
  trusted-LAN weakness, not part of the firmware authorization boundary. The
  secret is never published to MQTT. The retained `ip` field remains as
  diagnostics.
- **Compatibility:** `MASTER_MQTT_COMPAT` 2 -> 3, version `1.3.0.0`. Older HA
  builds keep display and module firmware traffic but cannot flash a gen-3
  master.

## Consequences

- Broker credentials or LAN access alone are no longer enough to flash the
  master; a captured `begin` cannot be replayed after the device reboots.
- The pairing secret is stored in plaintext NVS. Someone with physical flash
  access could read it, but physical access already allows a USB reflash.
  Flash encryption / secure boot are out of scope here.
- `chunk`, `flash` and `cancel` are not individually authenticated. An attacker
  with broker access can still disrupt an in-flight collection, but the digest
  check prevents any unauthorized image from becoming bootable. TLS protects
  all of them from passive observers.
- The web console is still unauthenticated. It can inject RS485 commands,
  rotate or reveal the pairing key, and reboot the board. It is a trusted-LAN
  debug tool, not part of the firmware authorization boundary.
- There is no ArduinoOTA recovery path after a bad flash; ESP-IDF rollback and
  USB flashing are the recovery mechanisms.
- HASC must store the pairing secret and sign `begin`; that work is a separate
  coordinated change in `H0u0uinKy0um4/SplitflapRebuild`. TLS is configured on
  the MQTT broker and Home Assistant MQTT integration around that change.
