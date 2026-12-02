# Split-Flap Master

The Split-Flap Master bridges Home Assistant over MQTT and the physical slave modules over RS485. It owns display commands, module discovery, calibration and module firmware updates.

## Language

**RS485 Bus**:
The half-duplex bus shared by the master and every **Slave Module**. Commands and replies travel as lines; module firmware updates use a separate binary framing inside the same bus.
_Avoid_: serial, wire

**Slave Module**:
One physical split-flap module on the **RS485 Bus**, addressed by a one-byte id. It reports its position, drum, movement state and firmware version.
_Avoid_: device, node, unit

**Display Command**:
An ordered set of requested flap characters for one or more **Slave Modules**, sent in the order the caller supplied.
_Avoid_: text command, write

**Firmware Image**:
The raw application bytes for one **Slave Module**, assembled from chunks and verified with a CRC-32 before it is written.
_Avoid_: binary, blob

**Bootloader**:
The resident program on a **Slave Module** that accepts a **Firmware Image** and controls when the updated application may boot.
_Avoid_: updater, flasher

**Status Payload**:
The retained MQTT document that reports master state, every known **Slave Module**, and the current module firmware session to Home Assistant.
_Avoid_: state message, telemetry

**RS485 Link**:
The single module that owns DE timing, echo suppression, line buffering, binary frames and console tracing for the **RS485 Bus**.
_Avoid_: serial driver, transport layer

**Bus Trace**:
The module that owns source registration and emits tagged console lines for Home Assistant requests, master bus commands and **Slave Module** replies.
_Avoid_: logger, debug output

**Module Runtime**:
The module that owns the live record of every **Slave Module**, its move windows, scan progress and post-move readback.
_Avoid_: display object, module cache

**Contract Snapshot**:
The module that turns version constants and peer replies into the fields and compatibility aliases published in the **Status Payload**.
_Avoid_: version helper, compat parser

**Master Control**:
The module that interprets Home Assistant commands, applies their effects on the **Module Runtime** or **Module Firmware Session**, and renders the **Status Payload**.
_Avoid_: MQTT callback, command handler

**Module Firmware Session**:
One image-assembly and bootloader exchange for a **Slave Module**, including boot policy, retry, cancellation and recovery of its **Display Command** state.
_Avoid_: OTA flasher, updater

**Master Firmware Session**:
One self-update of the master application. It streams a **Firmware Image** into the inactive OTA slot, verifies its SHA-256 before the boot marker is armed, and publishes its own progress in the **Status Payload**. It accepts a `begin` command only when the sender proves possession of the **Pairing Key**.
_Avoid_: master updater, self-flash task

**Pairing Key**:
A 32-byte secret generated once on the master, stored in NVS and printed through the web serial console: hardware USB serial plus browser scrollback on the trusted LAN. Home Assistant keeps the same secret in its integration configuration and uses it to authenticate firmware commands.
_Avoid_: OTA token, flashing password

**OTA Challenge**:
A random value published in `master_ota.challenge` and included in the HMAC that authorizes a master firmware `begin`. It changes on every boot, so a captured command cannot be replayed later.
_Avoid_: nonce (unless qualified as the OTA challenge)

**Broker Endpoint**:
The MQTT host and port the master connects to. It defaults to `MQTT_HOST` and
`MQTT_PORT` from `secrets.h` and can be replaced at runtime from the serial or
web console; the override is stored in NVS so an address change does not need a
rebuild.
_Avoid_: server IP, MQTT address (except when naming the console command)

**Device Config**:
The WiFi credentials, MQTT credentials, **Broker Endpoint** and public
**CA Certificate** stored in NVS by the `setup` and `ca set` commands. Runtime
values take precedence over `secrets.h`, so one prebuilt firmware image can be
provisioned for any installation. Stored values are not encrypted.
_Avoid_: secrets (unless naming `include/secrets.h`)

**Provisioning Wizard**:
The interactive `setup` command on the serial console. It prompts for WiFi,
Home Assistant address, MQTT port and credentials, hides secret input from
console scrollback, validates every field, then saves the **Device Config** and
reconnects.
_Avoid_: first-run page, configuration app

**Shared CA**:
The certificate authority generated and kept by the **Provisioning Helper**. Its
public certificate is copied to every master, so all of them trust the same
**Broker Certificate**.
_Avoid_: device CA, per-device CA

**CA Certificate**:
The public certificate of the **Shared CA**, stored on the master as the trust
anchor for the **TLS Transport**. The master never holds the CA private key.
_Avoid_: root cert, broker CA cert

**Provisioning Helper**:
The Home Assistant add-on that holds the **Shared CA** private key and the
broker private key, issues the **Broker Certificate**, installs it for the
**Broker Endpoint**, and shows the **CA Certificate** for USB copying.
_Avoid_: HA app, TLS setup page

**Broker Certificate**:
The certificate signed by the **Shared CA** for the broker private key and
trusted by the master's **TLS Transport**.
_Avoid_: server cert, MQTT certificate

**Valid Clock**:
The master state where its time is recent enough to check certificate validity
before opening the **TLS Transport**.
_Avoid_: NTP sync (NTP is only one way to reach it)

**TLS Transport**:
The certificate-verified MQTT connection between the master and the broker. It encrypts status, commands and firmware chunks; it is separate from the HMAC that authorizes a firmware `begin`.
_Avoid_: encrypted MQTT, secure OTA (unless the channel is being named)
