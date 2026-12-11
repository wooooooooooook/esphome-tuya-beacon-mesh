# ESPHome Tuya Beacon Mesh (P2) Component

An ESPHome external component for locally controlling Bluetooth-only **Tuya Beacon Mesh P2** lights (e.g., RGBCCT 8002 bulbs) directly from an ESP32 — **no Tuya cloud, no phone, and no Tuya Bluetooth gateway required**.

## Features

- **Full Tuya Beacon Mesh P2 protocol**: XXTEA (big-endian) + `beaconKey` XOR mask + CRC-8/SMBUS over 31-byte legacy BLE advertisements (`02 01 01 1B 03 <26B frame>`).
- **Multi-bulb support**: One `tuya_beacon_mesh` hub controls multiple bulbs (each with its own `node_id`, `local_key`, and optional ESPHome sub-device `device_id`).
- **Full RGBCCT Light entity**: Power (`DP 1`), mode (`DP 2`), white brightness (`DP 3`, 10–1000), color temperature (`DP 4`, 2700K–6500K), and RGB/HSV color (`DP 11`).
- **Dedicated source address (`0x8001`)**: Separated from the phone app so sequence numbers do not collide, persisted across reboots in flash.
- **`bluetooth_proxy` friendly**: Automatically pauses `esp32_ble_tracker` scanning while advertising, switches to a standard BLE Resolvable Private Address (`local_privacy`), transmits at up to `+20 dBm` (ESP32-S3/C3/C6) or `+9 dBm` (ESP32), and resumes scanning cleanly.
- **Responsive slider handling**: Latest-wins coalescing with configurable debounce (`150 ms` default) and early hold preemption (`300 ms`) prevents backlog when dragging RGB/brightness/color-temperature sliders.

## Requirements

- ESP32 / ESP32-S3 / ESP32-C3 / ESP32-C6 with **ESP-IDF** framework (`framework: type: esp-idf`).
- ESPHome 2025.7+ (for `esphome: devices:` sub-device support; tested on ESPHome `2026.9.1`).
- Your bulb's **`node_id`** (2-byte hex), **`local_key`** (16 ASCII chars or 32 hex chars), and home **`beacon_key`** (32 hex chars).

## Installation & Configuration

Add the repository via `external_components`:

```yaml
external_components:
  - source: github://woooooooooooook/esphome-tuya-beacon-mesh@main
    components: [tuya_beacon_mesh]

esphome:
  name: my-esp32-proxy
  devices:
    - id: tuya_rgbcct_8002
      name: "Tuya RGBCCT 8002"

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

## Recovering `beacon_key` and `node_id`

Because `beaconKey` is a plain 16-byte XOR mask applied after XXTEA encryption, you can recover it offline from **one captured ON frame** and **one captured OFF frame** plus your device's `localKey`:

```bash
python3 tools/recover_beacon_key.py \
  --local-key "YOUR_16_CHAR_LOCAL_KEY" \
  --on-frame  "0201011b030b68d00004...31_BYTE_HEX..." \
  --off-frame "0201011b030b68d00004...31_BYTE_HEX..."
```

The script verifies that both frames produce the exact same `beacon_key`, validates the frame CRC-8, and prints the bulb's `node_id` and suggested `initial_sequence`.

> **Important (Anti-Replay Window):** Tuya P2 bulbs drop frames whose sequence number jumps too far ahead (roughly >900 past the last accepted sequence) or falls behind. Set `initial_sequence` slightly ahead (e.g., `+16`) of the last sequence observed from the Tuya mobile app.

## Credits & Protocol References

- [oLucasAguilar/tuya-beacon-linux](https://github.com/oLucasAguilar/tuya-beacon-linux)
- [bbangert/universal_proxy — Tuya Beacon Mesh protocol notes](https://github.com/bbangert/universal_proxy/blob/main/docs/protocols/tuya_beacon_mesh.md)

## License

MIT
