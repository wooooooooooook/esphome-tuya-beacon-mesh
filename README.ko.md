# ESPHome Tuya Beacon Mesh (P2) 컴포넌트

> 🌐 **Language:** [English](README.md) | 한국어

ESP32에서 **Tuya 클라우드, 스마트폰, Tuya 블루투스 게이트웨이 없이** 블루투스 전용 **Tuya Beacon Mesh P2** 조명(예: RGBCCT 8002 전구)을 로컬로 직접 제어할 수 있는 ESPHome 외부 컴포넌트입니다.

## 주요 기능

- **Tuya Beacon Mesh P2 전체 프로토콜 구현**: XXTEA(빅엔디안) + `beaconKey` XOR 마스크 + CRC-8/SMBUS를 31바이트 레거시 BLE 광고(`02 01 01 1B 03 <26B 프레임>`)로 송출합니다.
- **멀티 전구 지원**: 하나의 `tuya_beacon_mesh` 허브로 여러 대의 전구(각각의 `node_id`, `local_key`, 선택적 ESPHome 서브디바이스 `device_id`)를 제어할 수 있습니다.
- **완전한 RGBCCT `light` 엔티티**: 전원(`DP 1`), 모드(`DP 2`), 백색 밝기(`DP 3`, 10–1000), 색온도(`DP 4`, 2700K–6500K), RGB/HSV 색상(`DP 11`)을 지원합니다.
- **전구별 DP / 색상 형식 옵션** (기존 기본값과 100% 호환): `power_dp`(기본 `1`, 예: `108`), `color_format`(기본 `4byte`, 또는 H·S·V를 2바이트 빅엔디안으로 보내는 `6byte_hsv`, S·V `0..1000`), `white_as_color`(화이트를 saturation `0` 색상 명령으로 전송).
- **옵트인 상태 피드백** (`request_ack: true`): DP 설정을 하위 명령 `05` 대신 `06`(ack 요청)으로 전송합니다. `0x8000`/`0x8001`로 오는 하위 명령 `07` P2 기기 리포트를 `beacon_key`로 언마스크·복호화해 Home Assistant 조명 상태에 반영합니다. Tuya 앱이나 게이트웨이가 만든 변경도 따라갑니다.
- **전용 소스 주소 (`0x8001`)**: 폰 앱과 소스 주소를 분리해 시퀀스 번호 충돌을 방지하며, 시퀀스 카운터는 플래시(NVS)에 자동 영속 저장됩니다.
- **`bluetooth_proxy` 완벽 공존**: 송출 시 `esp32_ble_tracker` 스캔을 잠시 일시정지하고 표준 BLE RPA(`local_privacy`)로 최대 `+20 dBm`(ESP32-S3/C3/C6) 또는 `+9 dBm`(구형 ESP32) 출력으로 브로드캐스트한 뒤 스캔을 자동 복귀합니다.
- **빠른 슬라이더 반응속도**: Latest-Wins 병합 + 디바운스(기본 `150 ms`) + 새 명령 도착 시 조기 전환(`300 ms`)으로 컬러휠·밝기·색온도 드래그 시 명령 밀림을 방지합니다.

## 요구 사항

- **ESP-IDF** 프레임워크를 사용하는 ESP32 / ESP32-S3 / ESP32-C3 / ESP32-C6 (`framework: type: esp-idf` 필수)
- ESPHome `2025.7+` (`esphome: devices:` 서브디바이스 지원; CI는 ESPHome 2026.12.x에서 실행)
- 선택적 상태 피드백을 쓰려면 `esp32_ble_tracker`와 허브의 `ble_tracker_id`가 필요합니다(수신 BLE 광고 처리).
- 전구의 **`node_id`** (2바이트 hex), **`local_key`** (16자 ASCII 또는 32자 hex), 홈 **`beacon_key`** (32자 hex)

## 설치 및 설정

`external_components`로 이 리포지토리를 추가합니다:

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
  ble_tracker_id: ble_tracker      # 선택사항 (esp32_ble_tracker / bluetooth_proxy 사용 시 지정)
  source_address: 0x8001           # 선택사항, 기본값 0x8001
  initial_sequence: 0x0210         # 선택사항, 기본값 0x0100 (플래시 영속 저장)
  tx_power: 20                     # 선택사항, dBm (-12..20; 구형 ESP32는 최대 +9로 자동 제한)
  frame_hold_ms: 800               # 선택사항, 기본값 800 ms
  debounce_ms: 150                 # 선택사항, 기본값 150 ms

light:
  - platform: tuya_beacon_mesh
    tuya_beacon_mesh_id: tuya_mesh
    name: "Light"
    device_id: tuya_rgbcct_8002
    node_id: 0x0004
    local_key: !secret tuya_rgbcct_local_key
    power_dp: 1                     # 선택사항, 기본값 1 (일부 P2 매입등은 108)
    color_format: 4byte             # 선택사항, 기본값 4byte 또는 6byte_hsv (H/S/V, S·V 0..1000)
    white_as_color: false           # 선택사항, 기본값 false; true면 화이트를 saturation 0 색상으로 전송
    request_ack: false              # 선택사항, 기본값 false; true면 하위 명령 06 전송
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

전체 설정 예제는 [examples/rgbcct_subdevice.yaml](examples/rgbcct_subdevice.yaml)을 참고하세요.

## `local_key`, `beacon_key`, `node_id`, `initial_sequence` 획득 방법

전구를 연동하려면 아래 4가지 값이 필요합니다:

| 항목 | 적용 범위 | 형식 | 설명 |
| :--- | :--- | :--- | :--- |
| `local_key` | 전구별 | 16자 ASCII (또는 32자 hex) | 기기 암호화 키 (XXTEA) |
| `beacon_key` | 홈 / 메시별 | 32자 hex (16바이트) | 같은 Tuya 홈 내 공유 XOR 마스크 |
| `node_id` | 전구별 | 16비트 hex (예: `0x0004`) | 전구에 할당된 메시 목적지 주소 |
| `initial_sequence` | 허브별 | 16비트 hex (예: `0x0210`) | 폰 앱의 마지막 `seq`보다 약간 앞선 시작 카운터 |

---

### Step 1 — `local_key` 얻기

가장 편한 방법을 선택하세요:

1. **TinyTuya (`tinytuya wizard`) — 권장**
   - [Tuya IoT Developer Platform](https://iot.tuya.com/)에서 무료 프로젝트를 만들고 Smart Life / Tuya Smart 앱 계정을 연결한 뒤 아래 명령을 실행합니다:
     ```bash
     pip install tinytuya
     python3 -m tinytuya wizard
     ```
   - 생성된 `devices.json`에서 해당 전구의 **`key`** (`local_key`)를 복사합니다.
2. **Home Assistant (`tuya_ble` / `localtuya`)**
   - 기존에 Tuya 통합구성요소로 등록한 적이 있다면 `/config/.storage/core.config_entries`에서 `local_key`를 확인할 수 있습니다.
3. **`tuya-beacon-linux` QR 로그인**
   - [oLucasAguilar/tuya-beacon-linux](https://github.com/oLucasAguilar/tuya-beacon-linux)의 `tuya-beacon login`을 실행해 Tuya 앱으로 QR 코드를 스캔하면 개발자 계정 없이도 `localKey`를 추출할 수 있습니다.

---

### Step 2 — 폰 앱의 ON / OFF BLE 광고 프레임 각 1개 캡처하기

`beacon_key`는 XXTEA 암호문 뒤에 적용되는 단순 16바이트 XOR 마스크이므로 클라우드 API 없이도 복구할 수 있습니다. Tuya / Smart Life 폰 앱에서 전구를 **1번 켜고(ON) 1번 끌 때(OFF)** 송출되는 31바이트 BLE 광고 프레임만 잡으면 됩니다.

- **방법 A — 기존 ESPHome `bluetooth_proxy` 활용 (Python + `aioesphomeapi`)**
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
- **방법 B — Linux PC (`btmon` / `hcidump`)**
  - `sudo btmon`을 켜두고 폰 앱에서 ON/OFF를 누른 뒤, `02 01 01 1B 03 0B ...` (또는 `02 01 06 1B 03 0B ...`)로 시작하는 31바이트 LE Advertising Report를 찾습니다.
- **raw 31바이트에서 ON / OFF 구분하는 법**:
  - 13번째 바이트(0부터 시작, `05` 바로 다음)가 평문 DP CRC-8입니다:
    - **`0x33`** = **ON** (`01 11 01 ...`)
    - **`0xD6`** = **OFF** (`01 11 00 ...`)
  - 8~9번째 바이트가 전구의 **`node_id`**(빅엔디안, 예: `00 04` → `0x0004`)입니다.
  - 10~11번째 바이트가 **`seq`** 카운터(빅엔디안)입니다.

---

### Step 3 — `beacon_key`, `node_id`, `initial_sequence` 자동 추출

포함된 복구 스크립트에 `local_key`와 캡처한 ON/OFF 31바이트 hex를 넣고 실행합니다:

```bash
python3 tools/recover_beacon_key.py \
  --local-key "YOUR_16_CHAR_LOCAL_KEY" \
  --on-frame  "0201011b030b68d0000401a10533...31바이트_HEX..." \
  --off-frame "0201011b030b68d0000401a505d6...31바이트_HEX..."
```

출력 예시:

```text
OK! Verified ON and OFF frames match.
  node_id          : 0x0004
  beacon_key       : 0123456789abcdef0123456789abcdef
  last_phone_seq   : 0x01A5 (421)
  suggested_init   : 0x01B5
```

추출된 `beacon_key`와 `local_key`는 `secrets.yaml`에 저장하고, `node_id`와 `initial_sequence`를 ESPHome YAML에 넣으면 완료입니다.

> **중요 (리플레이 방지 윈도우):** Tuya P2 전구는 마지막으로 수락한 `seq`보다 과거이거나 **너무 크게 점프한 값**(대략 `+900` 초과)을 조용히 무시합니다. `initial_sequence`는 항상 `last_phone_seq`보다 살짝 앞선 값(예: `+16`)으로 설정하세요.
>
> **팁 (전구 여러 대 추가):** 같은 Tuya 홈 안의 모든 전구는 동일한 `beacon_key`를 공유합니다. 전구를 추가할 때는 새 전구의 `local_key`와 `node_id`(캡처 프레임의 8~9번째 바이트)만 추가로 지정하면 됩니다.

## 상태 피드백 (옵트인)

전구가 BLE로 보고하는 상태를 Home Assistant가 따라가게 하려면:

1. `esp32_ble_tracker`(선택적으로 `bluetooth_proxy`)를 설정하고 허브에 `ble_tracker_id: ble_tracker`를 넘깁니다. 트래커가 없으면 리포트를 받을 수 없습니다.
2. 조명에 `request_ack: true`를 설정합니다. 명령은 `05`(무응답) 대신 `06`(ack 요청)으로 나갑니다.
3. 리포트 수신: P2 기기는 `0x8000` / `0x8001` 대상 하위 명령 `07` 리포트를 보냅니다. 이 컴포넌트는 `beacon_key`로 언마스크한 뒤 프레임 CRC-8을 검증하고, `beacon_key`로 16바이트 페이로드를 복호화(리포트는 XXTEA 키와 XOR 마스크 모두 홈 키 사용)한 뒤 페이로드 CRC-8을 확인합니다. 해석된 DP(`power_dp`, 모드 `DP 2`, 밝기 `DP 3`, 색온도 `DP 4`, 4바이트 또는 6바이트 HSV 색상 `DP 11`)는 전구로 명령을 되쏘지 않고 조명 상태에 반영됩니다.
4. Tuya 앱이나 게이트웨이 때문에 생긴 리포트도 받아들이므로 외부 변경을 따라갑니다. ESP32가 아직 명령을 송출 중일 때 도착한 리포트는 놓칠 수 있으며, 전구는 보통 리포트 광고를 여러 번 반복합니다.

P2 매입등(전원 DP 108, 6바이트 HSV 색상, 화이트 = saturation 0) 예:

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

예제는 [examples/rgbcct_subdevice.yaml](examples/rgbcct_subdevice.yaml)와 [examples/recessed_state_feedback.yaml](examples/recessed_state_feedback.yaml)를 참고하세요.

## 트러블슈팅 및 알려진 제한사항

### 전구가 전혀 반응하지 않을 때
1. **`initial_sequence` 확인 (리플레이 윈도우):** `seq`가 전구 내부 카운터보다 뒤처지거나 `+900` 이상 크게 점프하면 무시됩니다. 폰 앱에서 프레임 1개를 스니핑해 `last_phone_seq + 16`으로 맞추세요.
2. **`tx_power` 높이기 / ESP32 거리 좁히기:** 저가형 Tuya Beacon 전구는 알루미늄 방열판 내부에 안테나가 있어 수신 감도가 매우 약한 경우가 많습니다. ESP32-S3 / C3 / C6에서는 `tx_power: 20`(+20 dBm)을 유지하고, 구형 ESP32(최대 +9 dBm)는 전구에서 수 미터 이내에 배치하세요.
3. **`flags_byte` 확인:** 기본값은 `0x01`(안드로이드 Smart Life 캡처 기준)이지만, 일부 펌웨어는 `0x06`(`flags_byte: 0x06`)을 요구할 수 있습니다.
4. **ESP-IDF 프레임워크 확인:** 이 컴포넌트는 ESP-IDF Bluedroid API를 사용하므로 반드시 `framework: type: esp-idf`여야 합니다.

### 알려진 제한사항
- **상태 피드백은 옵트인이며 모델에 따라 다름:** 기본값은 하위 명령 `05`(ack 없음)로 단방향 제어입니다. `request_ack: true`면 `06`(ack 요청)을 보냅니다. 리포트를 지원하는 P2 전구는 `0x8000`/`0x8001`로 하위 명령 `07` 리포트를 보내고, `beacon_key`로 암호화·마스킹된 이 리포트가 HA 조명 상태를 갱신합니다. 리포트를 보내지 않는 전구는 단방향으로 남습니다. 벽 스위치 변경은 여전히 리포트가 없을 수 있습니다.
- **송출 중 짧은 스캔 일시정지:** `bluetooth_proxy`와 함께 사용할 경우 명령 1회당 약 1초간 BLE 스캔이 일시정지된 뒤 즉시 복귀합니다. 허브가 아직 광고 중일 때 전구가 보낸 리포트는 놓칠 수 있으며, 전구가 다시 광고하면 받습니다.
- **DP 맵 차이:** Tuya RGBCCT 8002(`DP 1` 전원, `DP 2` 모드, `DP 3` 밝기 10–1000, `DP 4` 색온도 0–1000, `DP 11` HSV 색상) 기준으로 검증되었습니다. 다른 P2 모델은 DP 번호가 다를 수 있으므로 `power_dp`를 사용하고, 6바이트 색상(`DP 11`, H·S·V 각 2바이트, S·V `0..1000`)과 화이트를 saturation `0`으로 보고하면 `color_format: 6byte_hsv`, `white_as_color: true`를 사용하세요.

## 참고 및 크레딧

- [oLucasAguilar/tuya-beacon-linux](https://github.com/oLucasAguilar/tuya-beacon-linux)
- [bbangert/universal_proxy — Tuya Beacon Mesh 프로토콜 분석 문서](https://github.com/bbangert/universal_proxy/blob/main/docs/protocols/tuya_beacon_mesh.md)

## 라이선스

MIT
