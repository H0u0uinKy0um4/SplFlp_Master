# Split-Flap master (ESP32-C3)

The bridge between Home Assistant and the RS485 split-flap modules. It owns the
bus, scans module ids, translates display commands into per-module moves,
publishes the retained status payload, and flashes module firmware over RS485.

The slave-side wire protocol, the OTA bootloader and the cross-repo version
model are owned by the `SplFlp_Slave_Attiny` repository:

- `PROTOCOL.md` - canonical RS485 and OTA contract
- `docs/VERSIONING.md` - compatibility generations and release rules
- `bootloader/README.md` - bootloader design and recovery

This repository implements the master side of those contracts. Do not fork the
protocol here; mirror the constants and link to the source above.

## Hardware and build

| Signal | ESP32-C3 pin | Slave side |
| --- | --- | --- |
| RS485 RX | GPIO5 | module TX (PA5) |
| RS485 TX | GPIO6 | module RX (PA7) |
| RS485 DE | GPIO7 | transceiver DE/RE |
| Baud | 9600 8N1 | same |

```bash
pio run                 # build
pio run -t upload       # flash the ESP32 over USB
```

ArduinoOTA is intentionally disabled. The first flash is over USB; later
master updates are authorized through Home Assistant over TLS-secured MQTT after
pairing. The browser console stays available for debugging.

Module Runtime can be tested on the host without hardware. The `native`
environment compiles only `ModuleRuntime.cpp` and `ContractSnapshot.cpp`
against a fake `LinkAdapter` and a fixed clock; no wire, payload or version
behaviour is simulated there.

```bash
pio test -e native      # 32 Unity tests
```

Configuration lives in `include/secrets.h` (WiFi + MQTT TLS) and
`include/Config.h` (pins, timeouts, scan slice). Copy
`include/secrets.example.h` to get started. A flashed device can also be
provisioned at runtime from the serial console — see **First-run setup** below —
so a prebuilt image is not tied to one WiFi network or Home Assistant host.
Values saved at runtime are stored in NVS and take precedence over `secrets.h`;
they are not encrypted.

MQTT is certificate-verified TLS on port 8883 by default. The CA comes from
`MQTT_CA_CERT` or, after `cert serve` succeeds, from the device-generated CA
stored in NVS; `MQTT_HOST` must match the broker certificate. With no CA the
firmware fails closed — there is no plaintext downgrade unless
`SPLFLAP_MQTT_TLS=0` is set explicitly. The default MQTT prefix is `splitflap`.
The build uses `min_spiffs.csv` to keep two 1.875 MB application slots on the
4 MB flash.

### MQTT TLS troubleshooting

PubSubClient `rc=-2` means the transport never opened. Two things must both be
in place:

- The broker listens for TLS on `MQTT_PORT` (Mosquitto: `listener 8883`,
  `cafile`, `certfile`, `keyfile`). Check it from a workstation with
  `openssl s_client -connect <host>:8883 -servername <host>`.
- `MQTT_CA_CERT` contains the CA that signed the broker certificate. When it is
  empty the ESP32 core refuses to open the TLS socket before any TCP connect,
  so the log reports `MQTT_CA_CERT is empty; TLS never starts`.

The broker certificate must cover `MQTT_HOST`: either use a DNS name in
`MQTT_HOST`, or put an `IP:<address>` subjectAltName in the certificate when
connecting by address.

### First-run setup

Type `setup` at the USB serial prompt and answer the questions:

```text
setup
  WiFi SSID
  WiFi password          (hidden)
  Home Assistant address [homeassistant.local]
  MQTT port              [8883]
  MQTT user
  MQTT password          (hidden)
```

Provisioning is USB-only: close the browser console before running `setup`. The
wizard refuses to start, and cancels immediately, if a browser client is
connected. Password prompts pause console echo and print asterisks only to the
USB port, so the secret is not stored in scrollback. Set `monitor_echo = no` in
any other serial terminal you use; otherwise the terminal program itself may
echo what you type before the device can hide it. The firmware echoes all
non-secret input, so disabling local echo does not make prompts invisible.

For values that already have a stored or `secrets.h` value, press Enter to keep
it. At a password/user prompt, `-` keeps the current value and an empty answer
clears it. `Ctrl+C` or `cancel` aborts without saving.

```text
setup                 guided provisioning
setup show            show settings with passwords masked
setup reset           forget stored values and fall back to secrets.h
```

The wizard validates every field before writing to NVS and then reconnects with
the new settings. The console stays reachable over WiFi, so a wrong address or
credential can always be corrected with `setup` or `mqtt reset`.

### Device-generated broker certificate

The device owns a private ECDSA P-256 CA. The companion HAOS add-on generates
the Mosquitto private key locally, sends a CSR to the device, and the device
signs it once:

```text
cert serve        open a one-time signing window (10 minutes)
cert status       show CA fingerprint, key state and token expiry
cert show         print the public CA certificate
cert stop         close the window early
cert reset        wipe the CA and start over
```

`cert serve` prints the device URL and a token. The broker certificate SAN must
include the configured MQTT host. After one successful signing the token is
consumed and the **CA private key is wiped**; only the public CA certificate is
kept on the device so TLS can verify the broker. To sign again, run
`cert reset` and reinstall the certificate in HAOS. If a window expires or is
stopped before a successful signing, just run `cert serve` again.

Clock accuracy matters: certificate dates are checked by mbedTLS. The firmware
waits for SNTP before signing or connecting with TLS. On a LAN without internet:

```text
time              show clock and NTP server
time set <epoch>  set the clock manually
ntp <server>      change the NTP server
```

The signing API and the HAOS add-on contract are documented in
`docs/cert-signing-api.md`; the trust-boundary decision is in
`docs/adr/0006-one-time-csr-provisioning.md`. Firmware issue:
[H0u0uinKy0um4/SplFlp_Master#4](https://github.com/H0u0uinKy0um4/SplFlp_Master/issues/4);
add-on handoff:
[H0u0uinKy0um4/hassio-addons#1](https://github.com/H0u0uinKy0um4/hassio-addons/issues/1).

### Provisioning the broker address

`MQTT_HOST`/`MQTT_PORT` in `secrets.h` are only defaults. The broker endpoint
can be replaced at runtime from the USB serial prompt or the browser console
(both feed the same command path) and is stored in NVS, so one image is not
tied to a single Home Assistant host:

```text
mqtt                      show the endpoint in use
mqtt 10.0.1.46            keep the current port
mqtt 10.0.1.46 8883       set host and port
mqtt homeassistant.local  resolve by DNS/mDNS
mqtt reset                fall back to secrets.h
```

The host may be an IPv4 address or a DNS/mDNS name. The console stays reachable
over WiFi even when the broker address is wrong, so `mqtt reset` is the recovery
path. Because the browser console is unauthenticated, anyone on the LAN can
also change this setting; firmware writes remain protected by the pairing HMAC.

## Web serial console

The `WebSerialConsole` library serves the browser console at
**http://splitflap.local/** and at the IP printed on USB serial. It bridges the
browser WebSocket to the USB serial port and keeps scrollback. The HTTP and
WebSocket servers are started in `setup()`.

The browser console is a debug tool, not an authenticated control surface:
anyone on the LAN can read the logs, type commands that reach the RS485 bus, or
use the built-in `restart` command. The `setup` wizard is the exception: it
refuses browser clients and runs only over USB. Keep the console on a trusted
network.

`src/BusTrace.cpp` registers output categories so serial lines stay labelled:

| Category | Tag | Badge | Used for |
| --- | --- | --- | --- |
| `ha` | `H` | HA | Home Assistant (MQTT) requests |
| `master` | `M` | MST | Commands the master puts on the bus |
| `slave` | `S` | SLV | Answers the slave modules send back |

```cpp
busTraceLine(BusSource::Master, "m1s");  // shown as an MST line in the browser
```

Console commands:

- `printsecret` prints the current pairing secret on USB serial and in the
  browser console.
- `!pair` rotates the pairing key and prints the new secret the same way.

First boot prints the initial secret the same way: USB serial plus browser
scrollback. The browser console is unauthenticated, so the initial secret,
`printsecret` and `!pair` are all visible to LAN clients that can reach it;
`!pair` is also a LAN-reachable DoS. Use the console only on a trusted network.
The secret is never published to MQTT.

## MQTT contract

### Commands (Home Assistant -> master)

| Topic | Payload |
| --- | --- |
| `<prefix>/command/display` | `{"modules":[{"id":1,"char":"A"},...]}`; the array order is the send order |
| `<prefix>/command/sync` | empty; republish status |
| `<prefix>/command/scan` | empty; incremental 1..255 bus scan |
| `<prefix>/command/update` | empty; refresh known modules |
| `<prefix>/command/calibrate` | movement/config actions (`goto`, `home`, `step`, `record`, `apply`, `clear_map`, `drum_write`, `refresh`, `get_pos`) |
| `<prefix>/command/firmware` | Module OTA image collection and session (`begin`, `chunk`, `flash`, `cancel`, `reset`) |
| `<prefix>/command/master_firmware` | Master self-update (`begin`, `chunk`, `flash`, `cancel`) |

### Status (master -> Home Assistant, retained)

```json
{
  "state": "online",
  "text": "HELLO",
  "version": "1.3.0.0",
  "bus_compat": 1,
  "mqtt_compat": 3,
  "compat": 3,
  "ip": "10.0.1.15",
  "master_ota": {
    "state": "idle",
    "progress": 0,
    "received": 0,
    "size": 0,
    "version": "1.3.0.0",
    "target_version": "",
    "error": "",
    "challenge": "0123456789abcdef0123456789abcdef",
    "paired": true
  },
  "scanning": false,
  "modules_count": 3,
  "modules": [
    {
      "id": 3,
      "state": "online",
      "online": true,
      "flap": "A",
      "current_step": 1234,
      "current_index": 7,
      "position_known": true,
      "busy": false,
      "total_steps": 4096,
      "home_offset": 2832,
      "auto_homing": true,
      "flap_list": " ABC...",
      "map_of_positions": "0=2832,1=2896,...",
      "fw_version": "1.0.1",
      "fw_bus_compat": 1,
      "fw_bus_compatible": true,
      "fw_compat": 1,
      "fw_compatible": true
    }
  ],
  "ota": {
    "state": "idle"
  }
}
```

`version`/`bus_compat`/`mqtt_compat` are the master's own version contract;
`compat` remains an alias for `mqtt_compat` for older Home Assistant builds.
Per-module `fw_version`/`fw_bus_compat` come from the slave's `m<id>s` reply;
`fw_bus_compatible` is omitted when the module does not report a version, and
`fw_compat`/`fw_compatible` remain aliases for the bus values. During a
flash session `ota` carries `state`, `module`, `progress`, `error` and the
module's `bootloader_version`. `ip` is additive diagnostic data. `master_ota`
is always present for the master's own self-update; its states are `idle`,
`collecting`, `applying`, `rebooting`, `done`, `failed` and `cancelled`.
`version` is the running master, `target_version` the image being collected,
`challenge` the current HMAC challenge and `paired` the pairing state.

## Master self-update (paired)

Only Home Assistant with the pairing secret can flash the master. The MQTT
connection carrying these commands is certificate-verified TLS, so the base64
image chunks are encrypted in transit and the broker is authenticated:

1. First USB boot generates a 32-byte pairing key and prints it through the web
   serial console as `[Pairing] secret: <64 hex>` — on USB serial and in browser
   scrollback. Enter it once in the SplitFlap OS integration. `!pair` rotates
   the key; `printsecret` shows it again.
2. The master publishes a fresh `master_ota.challenge` in its retained status.
   Home Assistant signs `begin` as
   `HMAC-SHA256(key, "sf-master-ota-v3\n" + challenge + "\n" + version +
   "\n" + size + "\n" + sha256)`. An invalid or replayed signature is rejected
   before any slot is reserved. Older firmware versions are refused.
3. `{"action":"begin","version":"...","sha256":"<64 hex>","size":N,
   "challenge":"<32 hex>","auth":"<64 hex>"}` reserves the inactive OTA slot.
4. `{"action":"chunk","data":"<base64>"}` decodes straight into that slot while
   hashing incrementally. No staging file is used: the 4 MB board has only a
   128 KB data partition. See `docs/adr/0001-master-ota-streaming.md`.
5. `{"action":"flash"}` verifies the digest and arms the boot marker only after
   the whole image passes; `{"action":"cancel"}` discards a partial collection.
   The device reboots on success.

A size/digest mismatch or a cancelled image never becomes bootable. Display,
scan, update and calibrate are refused only while `flash` is applying, not while
chunks are being collected. A bad first boot rolls back automatically. There is
no ArduinoOTA recovery path: use USB flashing if the device stops answering
MQTT. See `docs/adr/0002-paired-master-ota.md` and
`docs/adr/0003-tls-mqtt-transport.md`.

To publish the matching release assets:

```bash
pio run -e esp32-c3-devkitm-1
python3 scripts/make-release-assets.py
gh release create mqtt-compat-3 \
  .pio/build/esp32-c3-devkitm-1/firmware.bin \
  .pio/build/esp32-c3-devkitm-1/firmware.json \
  --title "MQTT compat 3" --notes "Paired and HMAC-authorized master app"
```

`firmware.json` carries `kind: "master-app"`, `schema`, `version`,
`mqtt_compat`, `bus_compat` (diagnostic only), `image`, `sha256`, `channel` and
`notes`, all derived from `include/Version.h` and the built image.

## Module OTA

The master receives a base64 image on `command/firmware`, assembles it, and
then owns the binary framing to the module. The full sequence:

1. `m<id>b` asks the running application to arm the boot flag and reset.
2. PING until the bootloader answers; the OTA protocol generation must match
   `OTA_PROTOCOL_VERSION`, otherwise the session fails **before** any write.
3. START_UPDATE with size + CRC-32 (arms the boot flag).
4. WRITE_PAGE for each 64-byte page with retries.
5. FINISH: the module verifies, clears the flag and resets.

A cancelled session with pages already written leaves the module in the
bootloader for a re-flash. Without pages, the master resets it back into the
intact application. Recovery details are in the slave `PROTOCOL.md`.

### First OTA from firmware older than 0.1

A device still reporting status `version: "1.1.0.0"` was built with the default
1.25 MB application partition. The current image is ~1.45 MB, so OTA is
rejected on the device with `OTA Error[1]: Could not begin update` and the host
only sees `No response from device`. The partition table cannot be changed by
OTA: flash the current build **once over USB** to install the two 1.875 MB
slots, then OTA works normally.

```bash
# with the ESP32-C3 connected on /dev/ttyACM0
~/.platformio/packages/tool-esptool/esptool --port /dev/ttyACM0 --baud 115200 \
  write_flash \
  0x0     .pio/build/esp32-c3-devkitm-1/bootloader.bin \
  0x8000  .pio/build/esp32-c3-devkitm-1/partitions.bin \
  0x10000 .pio/build/esp32-c3-devkitm-1/firmware.bin
```

A paired OTA of this image takes about two minutes. Do not interrupt it; a
flaky Wi-Fi link can turn a partial transfer into a `failed` `master_ota` state
with an `error` string in the retained status payload.

## Version

`include/Version.h` is the master's source of truth:

```c
#define MASTER_BUS_COMPAT 1         // shared with the slave (slave <-> master)
#define MASTER_MQTT_COMPAT 3        // shared with Home Assistant (MQTT JSON)
#define MASTER_RELEASE "0.0"        // reset for the MQTT compat 3 generation
#define MASTER_VERSION "1.3.0.0"    // <bus>.<mqtt>.<release>
#define OTA_PROTOCOL_VERSION 1      // bootloader framing generation
```

The master carries both compatibility domains because it bridges them. A
compatibility mismatch is visible, not fatal: display traffic keeps working,
HA warns, and only the OTA path is strict because it writes irreversible state.
The OTA protocol generation is a third, independent number; it changes only
with the bootloader framing or boot policy. The `mqtt-compat-3` tag coordinates
this repository with the slave and Home Assistant releases. See the slave's
`docs/VERSIONING.md` for the bump procedure.

## Source map

| Path | Purpose |
| --- | --- |
| `src/main.cpp` | Setup and loop |
| `src/BusTrace.cpp` | Console source registration and tagged line/byte emission |
| `src/Rs485Link.cpp` | Single owner of DE, echo, ASCII lines and binary frames |
| `include/LinkAdapter.h` | Link seam: real RS485 adapter and the native-test fake |
| `src/ModuleRuntime.cpp` | All Slave Module effects, scan, move windows, readback and one tick seam |
| `src/ContractSnapshot.cpp` | Version composition, state reply parsing and legacy aliases |
| `src/MasterControl.cpp` | MQTT command interpretation, bus effects and Status Payload |
| `src/network/WifiMqttHandler.cpp` | WiFi and certificate-verified MQTT TLS transport, discovery |
| `src/cert/CertAuthority.cpp` | Device CA generation, CSR signing, SAN validation and key wipe |
| `src/cert/CertServer.cpp` | Short-lived one-time CSR signing endpoint on port 81 |
| `src/console/CertCommands.cpp` | `cert`, `time` and `ntp` console commands |
| `src/time/TimeSync.cpp` | SNTP clock gate and manual clock fallback |
| `src/device/DeviceConfig.cpp` | NVS WiFi/MQTT credentials, CA certificate and `secrets.h` fallback |
| `src/console/SetupWizard.cpp` | Interactive `setup` wizard with hidden password input |
| `src/network/MqttServerConfig.cpp` | NVS broker endpoint with `secrets.h` fallback |
| `src/ModuleFirmwareSession.cpp` | Slave Module image assembly, bootloader session, recovery |
| `src/ota/MasterFirmwareSession.cpp` | Master self-update state machine, streaming and verification |
| `src/ota/Esp32FirmwareUpdater.cpp` | ESP32 `Update` adapter for the inactive OTA slot |
| `src/ota/Sha256.cpp` | Dependency-free incremental SHA-256 shared with host tests |
| `src/security/Esp32OtaAuthorizer.cpp` | NVS pairing key, challenge, HMAC and anti-rollback |
| `src/security/HmacSha256.cpp` | Portable HMAC-SHA256 shared with host tests |
| `src/security/OtaAuthorization.cpp` | Canonical auth message and version comparison |
| `scripts/make-release-assets.py` | Build `firmware.json` from `Version.h` and `firmware.bin` |
| `include/Config.h` | Pins, bus timing, scan limits |
| `include/Version.h` | Compatibility/release constants |
| `GLOSSARY.md` | Domain vocabulary used by the master modules |
