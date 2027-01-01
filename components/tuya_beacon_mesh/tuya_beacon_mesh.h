#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "esphome/core/component.h"
#include "esphome/core/preferences.h"

#ifdef USE_TUYA_BEACON_BLE_TRACKER
#include "esphome/components/esp32_ble_tracker/esp32_ble_tracker.h"
#endif

#ifdef USE_ESP_IDF
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#endif

namespace esphome {
namespace tuya_beacon_mesh {

static constexpr uint8_t HDR_CTRL = 0x0B;
static constexpr uint8_t HDR_PING = 0x13;
static constexpr uint8_t SUB_CMD_PING = 0x01;
static constexpr uint8_t SUB_CMD_SET_DPS = 0x05;
static constexpr uint8_t SUB_CMD_SET_DPS_ACK = 0x06;
static constexpr uint8_t SUB_CMD_REPORT = 0x07;

static constexpr uint8_t DP_POWER = 1;   // bool  (0x11, 1B)
static constexpr uint8_t DP_MODE = 2;    // enum  (0x41, 1B: 0=white, 1=colour)
static constexpr uint8_t DP_BRIGHT = 3;  // value (0x24, 4B BE: 10..1000)
static constexpr uint8_t DP_TEMP = 4;    // value (0x24, 4B BE: 0 warm .. 1000 cold)
static constexpr uint8_t DP_COLOUR = 11; // raw   (0x04, 4B: H_hi, H_lo, S, V or 0x06, 6B BE H/S/V 0..1000)

static constexpr uint8_t DP_TYPE_RAW = 0;
static constexpr uint8_t DP_TYPE_BOOL = 1;
static constexpr uint8_t DP_TYPE_VALUE = 2;
static constexpr uint8_t DP_TYPE_ENUM = 4;

enum class ColorFormat : uint8_t {
  RAW_4BYTE = 0,  // DP 11 raw: hue (2B BE), saturation (1B 0..100), value (1B 0..100)
  HSV_6BYTE = 1,  // DP 11 raw: hue, saturation, value (2B BE each; S/V 0..1000)
};

struct LightTarget {
  bool on{false};
  bool color_mode{false};
  float brightness{1.0f};
  float ct_cold{0.5f};  // 0.0 (warm) .. 1.0 (cold)
  float r{1.0f};
  float g{1.0f};
  float b{1.0f};
};

struct LastLightState {
  bool valid{false};
  bool on{false};
  bool color_mode{false};
  uint16_t bright{1000};  // 10..1000
  uint16_t temp{500};     // 0..1000
  uint16_t hue{0};        // 0..359
  uint16_t sat{1000};     // normalised 0..1000
  uint16_t val{1000};     // normalised 0..1000
};

// One decoded state report (sub-command 0x07). Only the data points present
// in the received frame have their `has_*` flag set.
struct StateReport {
  bool has_power{false};
  bool on{false};
  bool has_mode{false};
  uint8_t mode{0};  // 0 = white, 1 = colour
  bool has_bright{false};
  uint16_t bright{10};  // raw 10..1000
  bool has_temp{false};
  uint16_t temp{500};  // raw 0..1000
  bool has_colour{false};
  uint16_t hue{0};   // 0..359
  uint16_t sat{0};   // normalised 0..1000
  uint16_t val{0};   // normalised 0..1000
};

class TuyaBeaconLight;

struct NodeSlot {
  uint16_t node_id{0};
  uint8_t local_key[16]{0};
  LightTarget pending_light{};
  LastLightState last_state{};
  bool has_pending_light{false};
  bool has_pending_ping{false};

  // Per-light options (set by TuyaBeaconLight in setup()).
  uint8_t power_dp{DP_POWER};
  ColorFormat color_format{ColorFormat::RAW_4BYTE};
  bool white_as_color{false};
  bool request_ack{false};
  TuyaBeaconLight *light{nullptr};

  // State report de-duplication (same bulb report is re-advertised several times).
  bool report_seq_valid{false};
  uint16_t last_report_seq{0};
  uint32_t last_report_ms{0};
};

struct SeqStore {
  uint16_t seq;
  uint16_t init_seq;
};

class TuyaBeaconMeshHub : public Component
#ifdef USE_TUYA_BEACON_BLE_TRACKER
                          , public esp32_ble_tracker::ESPBTDeviceListener
#endif
{
 public:
  void setup() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::AFTER_BLUETOOTH; }

  void set_beacon_key(const std::string &hex_key);
  void set_source_address(uint16_t src) { this->source_address_ = src; }
  void set_initial_sequence(uint16_t seq) { this->initial_seq_ = seq; }
  void set_tx_power(int8_t dbm) { this->tx_power_dbm_ = dbm; }
  void set_frame_hold_ms(uint16_t ms) { this->frame_hold_ms_ = ms; }
  void set_debounce_ms(uint16_t ms) { this->debounce_ms_ = ms; }
  void set_adv_interval_ms(uint16_t ms) { this->adv_interval_ms_ = ms; }
  void set_flags_byte(uint8_t flags) { this->flags_byte_ = flags; }

#ifdef USE_TUYA_BEACON_BLE_TRACKER
  void set_ble_tracker(esp32_ble_tracker::ESP32BLETracker *tracker) { this->ble_tracker_ = tracker; }
#if defined(USE_ESP32_BLE_DEVICE)
  bool parse_device(const esp32_ble_tracker::ESPBTDevice &device) override;
#endif
#endif

  int register_node(uint16_t node_id, const std::string &local_key_str);
  void configure_light(int slot_idx, uint8_t power_dp, const std::string &color_format, bool white_as_color,
                       bool request_ack, TuyaBeaconLight *light);
  void enqueue_light(int slot_idx, const LightTarget &target);
  void enqueue_ping(int slot_idx);
  uint16_t get_sequence() const { return this->seq_.load(std::memory_order_relaxed); }
  bool is_ready() const { return this->ready_ && this->beacon_key_ready_; }

  static bool parse_key(const std::string &key_str, uint8_t out[16], bool allow_ascii);
  static uint8_t crc8_smbus(const uint8_t *data, size_t len);
  static void xxtea_encrypt(const uint8_t plain[16], const uint8_t key[16], uint8_t cipher[16]);
  static void xxtea_decrypt(const uint8_t cipher[16], const uint8_t key[16], uint8_t plain[16]);

 protected:
  void ensure_worker_();
  void worker_loop_();
  void prime_tx_power_();
  bool pause_scan_();
  void resume_scan_();
  void stop_adv_();
  bool has_any_pending_();
  void build_p2_adv_(uint8_t out[31], uint16_t dst, const uint8_t local_key[16], uint16_t seq, uint8_t hdr,
                     uint8_t sub_cmd, const uint8_t *payload, size_t payload_len);
  void tx_frame_now_(uint16_t dst, const uint8_t local_key[16], uint8_t hdr, uint8_t sub_cmd, const uint8_t *payload,
                     uint8_t payload_len, bool allow_preempt);
  void transmit_light_diff_(NodeSlot &slot, const LightTarget &t);
  bool handle_report_frame_(const uint8_t frame[26]);
  void apply_report_to_slot_(int slot_idx, const StateReport &report);
  void save_seq_();

  static void worker_task_trampoline_(void *arg);
  static void prime_task_trampoline_(void *arg);

  uint8_t beacon_key_[16]{0};
  bool beacon_key_ready_{false};
  bool ready_{false};
  uint16_t source_address_{0x8001};
  uint16_t initial_seq_{0x0100};
  std::atomic<uint16_t> seq_{0x0100};
  int8_t tx_power_dbm_{20};
  uint16_t frame_hold_ms_{800};
  uint16_t debounce_ms_{150};
  uint16_t adv_interval_ms_{25};
  uint8_t flags_byte_{0x01};

  ESPPreferenceObject seq_pref_{};
  std::vector<NodeSlot> slots_{};

#ifdef USE_TUYA_BEACON_BLE_TRACKER
  esp32_ble_tracker::ESP32BLETracker *ble_tracker_{nullptr};
#endif

#ifdef USE_ESP_IDF
  TaskHandle_t worker_task_{nullptr};
  portMUX_TYPE state_mux_ = portMUX_INITIALIZER_UNLOCKED;
  TickType_t last_update_tick_{0};
#endif
};

}  // namespace tuya_beacon_mesh
}  // namespace esphome
