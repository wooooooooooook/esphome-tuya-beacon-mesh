# ESPHome Tuya Beacon Mesh (P2) Component

> 🌐 **Language:** English | [한국어](README.ko.md)

An ESPHome external component for locally controlling Bluetooth-only **Tuya Beacon Mesh P2** lights (e.g., RGBCCT 8002 bulbs) directly from an ESP32 — **no Tuya cloud, no phone, and no Tuya Bluetooth gateway required**.

## Features

- **Full Tuya Beacon Mesh P2 protocol**: XXTEA (big-endian) + `beaconKey` XOR mask + CRC-8/SMBUS over 31-byte legacy BLE advertisements (`02 01 01 1B 03 <26B frame>`).
- **Multi-bulb support**: One `tuya_beacon_mesh` hub controls multiple bulbs (each with its own `node_id`, `local_key`, and optional ESPHome sub-device `device_id`).
- **Full RGBCCT Light entity**: Power (`DP 1`), mode (`DP 2`), white brightness (`DP 3`, 10–1000), color temperature (`DP 4`, 2700K–6500K), and RGB/HSV color (`DP 11`).
- **Per-light DP / colour format options** (backward compatible defaults): `power_dp` (default `1`, e.g. `108`), `color_format` (`4byte` default, or `6byte_hsv` with hue/saturation/value as 2-byte big-endian fields, S/V `0..1000`), and `white_as_color` (send white as a colour command with saturation `0`).
- **Opt-in state feedback** (`request_ack: true`): sends DP set with sub-command `06` (ack requested) instead of `05`; incoming P2 device reports to `0x8000`/`0x8001` with sub-command `07` are unmasked and decrypted with `beacon_key` and applied to the Home Assistant light state. Reports from the Tuya app or gateway are followed too.
- **Dedicated source address (`0x8001`)**: Separated from the phone app so sequence numbers do not collide, persisted across reboots in flash.
- **`bluetooth_proxy` friendly**: Automatically pauses `esp32_ble_tracker` scanning while advertising, switches to a standard BLE Resolvable Private Address (`local_privacy`), transmits at up to `+20 dBm` (ESP32-S3/C3/C6) or `+9 dBm` (ESP32), and resumes scanning cleanly.
- **Responsive slider handling**: Latest-wins coalescing with configurable debounce (`150 ms` default) and early hold preemption (`300 ms`) prevents backlog when dragging RGB/brightness/color-temperature sliders.

## Requirements

- ESP32 / ESP32-S3 / ESP32-C3 / ESP32-C6 with **ESP-IDF** framework (`framework: type: esp-idf`).
- ESPHome 2025.7+ (for `esphome: devices:` sub-device support; CI runs on ESPHome 2026.12.x).
- Optional state feedback requires `esp32_ble_tracker` and `ble_tracker_id` on the hub so incoming BLE advertisements can be received.
- Your bulb's **`node_id`** (2-byte hex), **`local_key`** (16 ASCII chars or 32 hex chars), and home **`beacon_key`** (32 hex chars).

## Installation & Configuration

Add the repository via `external_components`:

```yaml
external_components:
  - source: github://wooooooooooook/esphome-tuya-beacon-mesh@main
    components: [tuya_beacon_mesh]

esphome:
  name: my-esp32-proxy
  devices:
    - id: tuya_rgbcct_8002
      name: "Tuya RGBCCT 8002"
      relation: via

esp32:
  variant: ESP32S3
  framework:
    type: esp-idf

bluetooth_proxy:
esp32_ble_tracker:
  id: ble_tracker

tuya_beacon_mesh:
  id: tuya_mesh
  beacon_key: !secret tuya_beacon_key
  ble_tracker_id: ble_tracker      # optional, required if using esp32_ble_tracker / bluetooth_proxy
  source_address: 0x8001           # optional, default 0x8001
  initial_sequence: 0x0210         # optional, default 0x0100 (persisted in flash)
  tx_power: 20                     # optional, dBm (-12..20; clamped to +9 on classic ESP32)
  frame_hold_ms: 800               # optional, default 800 ms
  debounce_ms: 150                 # optional, default 150 ms

light:
  - platform: tuya_beacon_mesh
    tuya_beacon_mesh_id: tuya_mesh
    name: "Light"
    device_id: tuya_rgbcct_8002
    node_id: 0x0004
    local_key: !secret tuya_rgbcct_local_key
    power_dp: 1                     # optional, default 1 (e.g. 108 on some P2 recessed lights)
    color_format: 4byte             # optional, default 4byte; or 6byte_hsv (H/S/V, S and V 0..1000)
    white_as_color: false           # optional, default false; true sends white as saturation 0 colour
    request_ack: false              # optional, default false; true sends sub-command 06 instead of 05
    cold_white_color_temperature: 6500 K
    warm_white_color_temperature: 2700 K
    default_transition_length: 0s
    restore_mode: RESTORE_DEFAULT_OFF

button:
  - platform: tuya_beacon_mesh
    tuya_beacon_mesh_id: tuya_mesh
    name: "Ping Bulb"
    device_id: tuya_rgbcct_8002
    node_id: 0x0004
    local_key: !secret tuya_rgbcct_local_key
    entity_category: diagnostic

sensor:
  - platform: tuya_beacon_mesh
    tuya_beacon_mesh_id: tuya_mesh
    name: "Next Seq"
    device_id: tuya_rgbcct_8002
    entity_category: diagnostic
```

See [examples/rgbcct_subdevice.yaml](examples/rgbcct_subdevice.yaml) for a complete example.

## How to Obtain `local_key`, `beacon_key`, `node_id`, and `initial_sequence`

To configure a bulb, you need four values:

| Parameter | Scope | Format | Description |
| :--- | :--- | :--- | :--- |
| `local_key` | Per bulb | 16 ASCII chars (or 32 hex) | Device encryption key (XXTEA) |
| `beacon_key` | Per home / mesh | 32 hex chars (16 bytes) | XOR mask shared across your Tuya Beacon Mesh home |
| `node_id` | Per bulb | 16-bit hex (e.g. `0x0004`) | Destination mesh address assigned to the bulb |
| `initial_sequence` | Per hub | 16-bit hex (e.g. `0x0210`) | Starting counter slightly ahead of the phone app's last sequence |

---

### Step 1 — Get `local_key`

Pick whichever method is easiest for your setup:

1. **TinyTuya (`tinytuya wizard`) — recommended**
   - Create a free project on the [Tuya IoT Developer Platform](https://iot.tuya.com/), link your Smart Life / Tuya Smart app account, and run:
     ```bash
     pip install tinytuya
     python3 -m tinytuya wizard
     ```
   - Find your bulb in the generated `devices.json` and copy its **`key`** (`local_key`).
2. **Home Assistant (`tuya_ble` / `localtuya`)**
   - If the device was previously fetched via a Tuya integration, you can read its `local_key` from `/config/.storage/core.config_entries`.
3. **QR Login via `tuya-beacon-linux`**
   - Run `tuya-beacon login` from [oLucasAguilar/tuya-beacon-linux](https://github.com/oLucasAguilar/tuya-beacon-linux) and scan the QR code with the Smart Life / Tuya Smart app to retrieve the device's `localKey` without creating a developer account.

---

### Step 2 — Capture One ON and One OFF BLE Advertisement

Because `beacon_key` is a plain 16-byte XOR mask applied after XXTEA encryption, you do **not** need cloud API access to obtain `beacon_key` or `node_id`. You only need **one ON frame** and **one OFF frame** broadcast by the Tuya / Smart Life phone app:

- **Option A — Existing ESPHome `bluetooth_proxy` (Python + `aioesphomeapi`)**
  ```python
  import asyncio, aioesphomeapi

  async def main():
      c = aioesphomeapi.APIClient("192.168.0.100", 6053, None, noise_psk="YOUR_NOISE_PSK")
      await c.connect(login=True)
      def on_raw(resp):
          for adv in resp.advertisements:
              if len(adv.data) == 31 and adv.data[3] == 0x1B and adv.data[4] == 0x03 and adv.data[5] == 0x0B:
                  dpcrc = adv.data[13]
                  label = "ON" if dpcrc == 0x33 else ("OFF" if dpcrc == 0xD6 else f"DP(0x{dpcrc:02X})")
                  print(f"{label:4s} seq=0x{adv.data[10]:02x}{adv.data[11]:02x} raw={adv.data.hex()}")
      unsub = c.subscribe_bluetooth_le_raw_advertisements(on_raw)
      await asyncio.sleep(30)
      unsub()
      await c.disconnect()

  asyncio.run(main())
  ```
- **Option B — Linux PC (`btmon` / `hcidump`)**
  - Run `sudo btmon` while toggling the bulb ON and OFF in the phone app, and look for 31-byte LE Advertising Reports containing `02 01 01 1B 03 0B ...` (or `02 01 06 1B 03 0B ...`).
- **How to tell ON vs OFF in a raw 31-byte capture**:
  - Byte `13` (0-indexed, right after `05`) is the plaintext DP CRC-8:
    - **`0x33`** = **ON** (`01 11 01 ...`)
    - **`0xD6`** = **OFF** (`01 11 00 ...`)
  - Bytes `8..9` are the bulb's **`node_id`** (big-endian, e.g., `00 04` → `0x0004`).
  - Bytes `10..11` are the **`seq`** counter (big-endian).

---

### Step 3 — Recover `beacon_key`, `node_id`, and `initial_sequence`

Run the included recovery script with your `local_key` and the two captured 31-byte hex strings:

```bash
python3 tools/recover_beacon_key.py \
  --local-key "YOUR_16_CHAR_LOCAL_KEY" \
  --on-frame  "0201011b030b68d0000401a10533...31_BYTE_HEX..." \
  --off-frame "0201011b030b68d0000401a505d6...31_BYTE_HEX..."
```

Example output:

```text
OK! Verified ON and OFF frames match.
  node_id          : 0x0004
  beacon_key       : 0123456789abcdef0123456789abcdef
  last_phone_seq   : 0x01A5 (421)
  suggested_init   : 0x01B5
```

Copy `beacon_key` and `local_key` into your `secrets.yaml`, and set `node_id` and `initial_sequence` in your ESPHome YAML.

> **Important (Anti-Replay Window):** Tuya P2 bulbs silently drop frames whose sequence number jumps too far ahead (roughly `>900` past the last accepted sequence) or falls behind. Always set `initial_sequence` slightly ahead (e.g., `+16`) of `last_phone_seq`, and avoid jumping hundreds/thousands of steps at once.
>
> **Tip (Multiple Bulbs):** Every bulb in the same Tuya home shares the same `beacon_key`. For additional bulbs, you only need each bulb's `local_key` and `node_id` (bytes `8..9` of a captured frame addressed to that bulb).

## State Feedback (Opt-in)

To let Home Assistant follow the bulb's state reported over BLE:

1. Configure `esp32_ble_tracker` (and optionally `bluetooth_proxy`) and pass its ID to the hub as `ble_tracker_id: ble_tracker`. Without a tracker the hub cannot receive reports.
2. Set `request_ack: true` on the light. Commands then use sub-command `06` (ack wanted) instead of `05` (no ack).
3. Listen for reports: P2 devices send reports to `0x8000` / `0x8001` with sub-command `07`. This component unmasks with `beacon_key`, verifies the frame CRC-8, decrypts the 16-byte payload with `beacon_key` (reports use the home key for both XXTEA and the XOR mask), and checks the payload CRC-8. Decoded DPs (`power_dp`, mode `DP 2`, brightness `DP 3`, colour temperature `DP 4`, colour `DP 11` in 4-byte or 6-byte HSV) update the light state without echoing a command back to the bulb.
4. Reports caused by the Tuya app or gateway are accepted as well, so HA follows external changes. A report that arrives while the ESP32 is still advertising a command may be missed; the bulb usually repeats its report advertisement.

Example for P2 recessed lights (power on DP 108, 6-byte HSV colour, white as saturation 0):

```yaml
light:
  - platform: tuya_beacon_mesh
    tuya_beacon_mesh_id: tuya_mesh
    name: "Recessed Light"
    node_id: 0x0005
    local_key: !secret recessed_local_key
    power_dp: 108
    color_format: 6byte_hsv
    white_as_color: true
    request_ack: true
```

See [examples/rgbcct_subdevice.yaml](examples/rgbcct_subdevice.yaml) and [examples/recessed_state_feedback.yaml](examples/recessed_state_feedback.yaml).

## Troubleshooting & Known Limitations

### Bulb does not respond at all
1. **Check `initial_sequence` (Anti-Replay Window):** Tuya P2 bulbs silently drop frames whose sequence number is behind the last accepted counter **or jumps too far ahead** (roughly `>900`). Sniff one frame from the Tuya phone app and set `initial_sequence` to `last_phone_seq + 16`.
2. **Increase `tx_power` / move ESP32 closer:** Many budget Tuya Beacon bulbs have heavily attenuated internal antennas inside aluminum heatsinks. On ESP32-S3 / C3 / C6, keep `tx_power: 20` (+20 dBm). On classic ESP32 (max +9 dBm), place the ESP32 within a few meters of the bulb.
3. **Check `flags_byte`:** Default is `0x01` (matching Android Smart Life captures). Some firmware revisions require `0x06` (`flags_byte: 0x06`).
4. **Verify ESP-IDF framework:** This component uses ESP-IDF Bluedroid APIs (`esp_ble_gap_config_local_privacy`, `esp_ble_gap_config_adv_data_raw`) and requires `framework: type: esp-idf`.

### Known Limitations
- **State feedback is opt-in and model dependent:** by default commands are sent with sub-command `05` (no ack) and are one-way. With `request_ack: true` the hub sends `06` (ack requested). P2 lights that support reports answer with a `07` report to `0x8000`/`0x8001`, encrypted and masked with `beacon_key`, which updates the HA light state. Bulbs that never report remain one-way. Changes made at a wall switch may still not produce a report.
- **Brief scan pause during transmission:** When sharing an ESP32 with `bluetooth_proxy`, BLE scanning is paused for ~1 second per command burst and automatically resumed immediately afterward. A report sent while the hub is still advertising may be missed until the bulb re-advertises it.
- **DP map variations:** Tested on Tuya RGBCCT 8002 (`DP 1` power, `DP 2` mode, `DP 3` brightness 10–1000, `DP 4` color temp 0–1000, `DP 11` HSV color). Other P2 models may use different DP IDs — use `power_dp`, and for 6-byte colour (`DP 11`, hue/saturation/value 2 bytes each, S/V `0..1000`) use `color_format: 6byte_hsv` and `white_as_color: true` when white is reported as saturation `0`.

## Credits & Protocol References

- [oLucasAguilar/tuya-beacon-linux](https://github.com/oLucasAguilar/tuya-beacon-linux)
- [bbangert/universal_proxy — Tuya Beacon Mesh protocol notes](https://github.com/bbangert/universal_proxy/blob/main/docs/protocols/tuya_beacon_mesh.md)

## License

MIT
