#include "tuya_beacon_mesh.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

#ifdef USE_ESP_IDF
#include <esp_bt.h>
#include <esp_bt_device.h>
#include <esp_bt_main.h>
#include <esp_err.h>
#include <esp_gap_ble_api.h>
#endif

namespace esphome {
namespace tuya_beacon_mesh {

static const char *const TAG = "tuya_beacon_mesh";

static constexpr uint16_t MIN_HOLD_ON_PREEMPT_MS = 300;
static constexpr uint16_t STACK_SETTLE_MS = 15;
static constexpr uint16_t PRIVACY_SETTLE_MS = 50;
static constexpr uint16_t SCAN_STOP_TIMEOUT_MS = 1500;

static inline uint8_t hex_nibble(char c) {
  if (c >= '0' && c <= '9') return static_cast<uint8_t>(c - '0');
  if (c >= 'a' && c <= 'f') return static_cast<uint8_t>(c - 'a' + 10);
  if (c >= 'A' && c <= 'F') return static_cast<uint8_t>(c - 'A' + 10);
  return 0;
}

static inline uint32_t read_be32(const uint8_t *p) {
  return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
         (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

static inline void write_be32(uint8_t *p, uint32_t v) {
  p[0] = static_cast<uint8_t>((v >> 24) & 0xFF);
  p[1] = static_cast<uint8_t>((v >> 16) & 0xFF);
  p[2] = static_cast<uint8_t>((v >> 8) & 0xFF);
  p[3] = static_cast<uint8_t>(v & 0xFF);
}

static inline size_t append_dp_bool(uint8_t *buf, size_t off, uint8_t dp, bool v) {
  buf[off++] = dp;
  buf[off++] = static_cast<uint8_t>((DP_TYPE_BOOL << 4) | 1);
  buf[off++] = v ? 1 : 0;
  return off;
}

static inline size_t append_dp_enum(uint8_t *buf, size_t off, uint8_t dp, uint8_t v) {
  buf[off++] = dp;
  buf[off++] = static_cast<uint8_t>((DP_TYPE_ENUM << 4) | 1);
  buf[off++] = v;
  return off;
}

static inline size_t append_dp_u32(uint8_t *buf, size_t off, uint8_t dp, uint32_t v) {
  buf[off++] = dp;
  buf[off++] = static_cast<uint8_t>((DP_TYPE_VALUE << 4) | 4);
  write_be32(buf + off, v);
  return off + 4;
}

static inline size_t append_dp_colour(uint8_t *buf, size_t off, uint16_t hue, uint8_t sat, uint8_t val) {
  buf[off++] = DP_COLOUR;
  buf[off++] = static_cast<uint8_t>((DP_TYPE_RAW << 4) | 4);
  buf[off++] = static_cast<uint8_t>((hue >> 8) & 0xFF);
  buf[off++] = static_cast<uint8_t>(hue & 0xFF);
  buf[off++] = sat;
  buf[off++] = val;
  return off;
}

static inline void rgb_to_hsv(float r, float g, float b, uint16_t &h_out, uint8_t &s_out, uint8_t &v_out) {
  float mx = std::max({r, g, b});
  float mn = std::min({r, g, b});
  float d = mx - mn;
  float h = 0.0f;
  if (d > 1e-5f) {
    if (mx == r)
      h = 60.0f * fmodf(((g - b) / d) + 6.0f, 6.0f);
    else if (mx == g)
      h = 60.0f * (((b - r) / d) + 2.0f);
    else
      h = 60.0f * (((r - g) / d) + 4.0f);
  }
  float s = (mx > 1e-5f) ? (d / mx) : 0.0f;
  h_out = static_cast<uint16_t>(lroundf(h)) % 360;
  s_out = static_cast<uint8_t>(std::clamp<long>(lroundf(s * 100.0f), 0, 100));
  v_out = static_cast<uint8_t>(std::clamp<long>(lroundf(mx * 100.0f), 1, 100));
}

#ifdef USE_ESP_IDF
static esp_power_level_t dbm_to_esp_pwr(int8_t dbm) {
#if defined(CONFIG_IDF_TARGET_ESP32S3) || defined(CONFIG_IDF_TARGET_ESP32C3) || defined(CONFIG_IDF_TARGET_ESP32C6)
  if (dbm >= 20) return ESP_PWR_LVL_P20;
  if (dbm >= 18) return ESP_PWR_LVL_P18;
  if (dbm >= 15) return ESP_PWR_LVL_P15;
  if (dbm >= 12) return ESP_PWR_LVL_P12;
#elif defined(CONFIG_IDF_TARGET_ESP32H2) || defined(CONFIG_IDF_TARGET_ESP32H4)
  if (dbm >= 18) return ESP_PWR_LVL_P18;
  if (dbm >= 15) return ESP_PWR_LVL_P15;
  if (dbm >= 12) return ESP_PWR_LVL_P12;
#endif
  if (dbm >= 9) return ESP_PWR_LVL_P9;
  if (dbm >= 6) return ESP_PWR_LVL_P6;
  if (dbm >= 3) return ESP_PWR_LVL_P3;
  if (dbm >= 0) return ESP_PWR_LVL_N0;
  if (dbm >= -3) return ESP_PWR_LVL_N3;
  if (dbm >= -6) return ESP_PWR_LVL_N6;
  if (dbm >= -9) return ESP_PWR_LVL_N9;
  return ESP_PWR_LVL_N12;
}
#endif

bool TuyaBeaconMeshHub::parse_key(const std::string &key_str, uint8_t out[16], bool allow_ascii) {
  if (allow_ascii && key_str.size() == 16) {
    memcpy(out, key_str.data(), 16);
    return true;
  }
  if (key_str.size() == 32) {
    for (int i = 0; i < 16; i++) {
      out[i] = static_cast<uint8_t>((hex_nibble(key_str[2 * i]) << 4) | hex_nibble(key_str[2 * i + 1]));
    }
    return true;
  }
  return false;
}

uint8_t TuyaBeaconMeshHub::crc8_smbus(const uint8_t *data, size_t len) {
  uint8_t c = 0x00;
  for (size_t i = 0; i < len; i++) {
    c ^= data[i];
    for (int bit = 0; bit < 8; bit++) {
      c = (c & 0x80) ? static_cast<uint8_t>((c << 1) ^ 0x07) : static_cast<uint8_t>(c << 1);
    }
  }
  return c;
}

void TuyaBeaconMeshHub::xxtea_encrypt(const uint8_t plain[16], const uint8_t key[16], uint8_t cipher[16]) {
  uint32_t v[4], k[4];
  for (int i = 0; i < 4; i++) {
    v[i] = read_be32(plain + 4 * i);
    k[i] = read_be32(key + 4 * i);
  }
  constexpr uint32_t DELTA = 0x9E3779B9u;
  uint32_t sum = 0;
  uint32_t z = v[3];
  for (int round = 0; round < 19; round++) {
    sum += DELTA;
    uint32_t e = (sum >> 2) & 3u;
    for (int p = 0; p < 4; p++) {
      uint32_t y = v[(p + 1) & 3];
      uint32_t mx = (((z >> 5) ^ (y << 2)) + ((y >> 3) ^ (z << 4))) ^ ((sum ^ y) + (k[(p & 3) ^ e] ^ z));
      z = v[p] = v[p] + mx;
    }
  }
  for (int i = 0; i < 4; i++) write_be32(cipher + 4 * i, v[i]);
}

void TuyaBeaconMeshHub::set_beacon_key(const std::string &hex_key) {
  this->beacon_key_ready_ = parse_key(hex_key, this->beacon_key_, false);
}

int TuyaBeaconMeshHub::register_node(uint16_t node_id, const std::string &local_key_str) {
  for (size_t i = 0; i < this->slots_.size(); i++) {
    if (this->slots_[i].node_id == node_id) return static_cast<int>(i);
  }
  NodeSlot slot;
  slot.node_id = node_id;
  if (!parse_key(local_key_str, slot.local_key, true)) {
    ESP_LOGE(TAG, "Invalid local_key for node 0x%04X", node_id);
    return -1;
  }
  this->slots_.push_back(slot);
  return static_cast<int>(this->slots_.size() - 1);
}

void TuyaBeaconMeshHub::setup() {
  uint32_t pref_hash = fnv1_hash("tuya_beacon_mesh_seq_v2") ^ static_cast<uint32_t>(this->source_address_);
  this->seq_pref_ = global_preferences->make_preference<SeqStore>(pref_hash);
  SeqStore saved{};
  if (this->seq_pref_.load(&saved) && saved.init_seq == this->initial_seq_) {
    this->seq_.store(saved.seq, std::memory_order_relaxed);
  } else {
    this->seq_.store(this->initial_seq_, std::memory_order_relaxed);
    this->save_seq_();
  }

#ifdef USE_ESP_IDF
  xTaskCreate(prime_task_trampoline_, "tuya_txpwr", 3072, this, 2, nullptr);
#endif
  this->ready_ = true;
}

void TuyaBeaconMeshHub::dump_config() {
  uint16_t cur_seq = this->get_sequence();
  ESP_LOGCONFIG(TAG, "Tuya Beacon Mesh P2 Hub:");
  ESP_LOGCONFIG(TAG, "  Source Address: 0x%04X", this->source_address_);
  ESP_LOGCONFIG(TAG, "  Sequence: 0x%04X (%u)", cur_seq, cur_seq);
  ESP_LOGCONFIG(TAG, "  TX Power: %d dBm", this->tx_power_dbm_);
  ESP_LOGCONFIG(TAG, "  Frame Hold: %u ms, Debounce: %u ms, Adv Interval: %u ms",
                this->frame_hold_ms_, this->debounce_ms_, this->adv_interval_ms_);
  ESP_LOGCONFIG(TAG, "  Registered Nodes: %u", static_cast<unsigned>(this->slots_.size()));
}

void TuyaBeaconMeshHub::save_seq_() {
  SeqStore st{this->get_sequence(), this->initial_seq_};
  this->seq_pref_.save(&st);
}

void TuyaBeaconMeshHub::build_p2_adv_(uint8_t out[31], uint16_t dst, const uint8_t local_key[16], uint16_t seq,
                                      uint8_t hdr, uint8_t sub_cmd, const uint8_t *payload, size_t payload_len) {
  uint8_t plain[16] = {0};
  if (payload != nullptr && payload_len > 0) {
    memcpy(plain, payload, std::min<size_t>(payload_len, 16));
  }
  uint8_t cipher[16];
  xxtea_encrypt(plain, local_key, cipher);

  uint8_t crc_buf[25];
  crc_buf[0] = static_cast<uint8_t>(hdr & 0xFC);
  crc_buf[1] = static_cast<uint8_t>((this->source_address_ >> 8) & 0xFF);
  crc_buf[2] = static_cast<uint8_t>(this->source_address_ & 0xFF);
  crc_buf[3] = static_cast<uint8_t>((dst >> 8) & 0xFF);
  crc_buf[4] = static_cast<uint8_t>(dst & 0xFF);
  crc_buf[5] = static_cast<uint8_t>((seq >> 8) & 0xFF);
  crc_buf[6] = static_cast<uint8_t>(seq & 0xFF);
  crc_buf[7] = sub_cmd;
  crc_buf[8] = crc8_smbus(plain, 16);
  memcpy(crc_buf + 9, cipher, 16);
  uint8_t check = crc8_smbus(crc_buf, sizeof(crc_buf));

  out[0] = 0x02;
  out[1] = 0x01;
  out[2] = this->flags_byte_;
  out[3] = 0x1B;
  out[4] = 0x03;
  out[5] = hdr;
  memcpy(out + 6, crc_buf + 1, 8);
  for (int i = 0; i < 16; i++) out[14 + i] = static_cast<uint8_t>(cipher[i] ^ this->beacon_key_[i]);
  out[30] = check;
}

bool TuyaBeaconMeshHub::pause_scan_() {
#ifdef USE_TUYA_BEACON_BLE_TRACKER
  if (this->ble_tracker_ == nullptr) return true;
  this->ble_tracker_->stop_scan();
  for (uint16_t waited = 0; waited < SCAN_STOP_TIMEOUT_MS; waited += 10) {
    if (this->ble_tracker_->get_scanner_state() == esp32_ble_tracker::ScannerState::IDLE) return true;
    if (this->ble_tracker_->scan_running()) this->ble_tracker_->stop_scan();
    vTaskDelay(pdMS_TO_TICKS(10));
  }
  ESP_LOGW(TAG, "BLE scan did not stop within %ums", SCAN_STOP_TIMEOUT_MS);
  return false;
#else
  return true;
#endif
}

void TuyaBeaconMeshHub::resume_scan_() {
#ifdef USE_TUYA_BEACON_BLE_TRACKER
  if (this->ble_tracker_ == nullptr) return;
  this->ble_tracker_->set_scan_continuous(true);
  if (this->ble_tracker_->get_scanner_state() == esp32_ble_tracker::ScannerState::IDLE) {
    this->ble_tracker_->start_scan();
  }
  for (uint16_t waited = 0; waited < 1000; waited += 10) {
    if (this->ble_tracker_->scan_running()) return;
    vTaskDelay(pdMS_TO_TICKS(10));
  }
  ESP_LOGW(TAG, "BLE scan not RUNNING yet after resume");
#endif
}

void TuyaBeaconMeshHub::stop_adv_() {
#ifdef USE_ESP_IDF
  esp_err_t err = esp_ble_gap_stop_advertising();
  if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
    ESP_LOGW(TAG, "stop_advertising: %s", esp_err_to_name(err));
  }
#endif
}

bool TuyaBeaconMeshHub::has_any_pending_() {
  for (const auto &s : this->slots_) {
    if (s.has_pending_light || s.has_pending_ping) return true;
  }
  return false;
}

void TuyaBeaconMeshHub::tx_frame_now_(uint16_t dst, const uint8_t local_key[16], uint8_t hdr, uint8_t sub_cmd,
                                      const uint8_t *payload, uint8_t payload_len, bool allow_preempt) {
#ifdef USE_ESP_IDF
  uint16_t seq = this->seq_.fetch_add(1, std::memory_order_relaxed);

  uint8_t adv[31];
  this->build_p2_adv_(adv, dst, local_key, seq, hdr, sub_cmd, payload, payload_len);

  this->stop_adv_();
  vTaskDelay(pdMS_TO_TICKS(STACK_SETTLE_MS));

  esp_err_t err = esp_ble_gap_config_adv_data_raw(adv, sizeof(adv));
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "config_adv_data_raw failed: %s", esp_err_to_name(err));
    return;
  }
  vTaskDelay(pdMS_TO_TICKS(STACK_SETTLE_MS));

  esp_ble_adv_params_t params = {};
  params.adv_int_min = static_cast<uint16_t>(this->adv_interval_ms_ / 0.625f);
  params.adv_int_max = params.adv_int_min;
  params.adv_type = ADV_TYPE_IND;
  params.own_addr_type = BLE_ADDR_TYPE_RPA_PUBLIC;
  params.channel_map = ADV_CHNL_ALL;
  params.adv_filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY;
  params.peer_addr_type = BLE_ADDR_TYPE_PUBLIC;

  err = esp_ble_gap_start_advertising(&params);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "start_advertising failed: %s", esp_err_to_name(err));
    return;
  }
  ESP_LOGD(TAG, "TX src=0x%04X dst=0x%04X seq=0x%04X hdr=0x%02X sub=0x%02X len=%u",
           this->source_address_, dst, seq, hdr, sub_cmd, static_cast<unsigned>(payload_len));

  for (uint16_t elapsed = 0; elapsed < this->frame_hold_ms_; elapsed += 50) {
    vTaskDelay(pdMS_TO_TICKS(50));
    if (allow_preempt && elapsed + 50 >= MIN_HOLD_ON_PREEMPT_MS) {
      portENTER_CRITICAL(&this->state_mux_);
      bool newer = this->has_any_pending_();
      portEXIT_CRITICAL(&this->state_mux_);
      if (newer) break;
    }
  }
  this->stop_adv_();
#endif
}

void TuyaBeaconMeshHub::transmit_light_diff_(NodeSlot &slot, const LightTarget &t) {
  auto &last = slot.last_state;
  if (!t.on) {
    if (!last.valid || last.on) {
      uint8_t pl[16];
      uint8_t len = static_cast<uint8_t>(append_dp_bool(pl, 0, DP_POWER, false));
      this->tx_frame_now_(slot.node_id, slot.local_key, HDR_CTRL, SUB_CMD_SET_DPS, pl, len, true);
    }
    last.valid = true;
    last.on = false;
    return;
  }

  uint16_t bright_tuya = static_cast<uint16_t>(std::clamp<long>(lroundf(10.0f + t.brightness * 990.0f), 10, 1000));
  uint16_t temp_tuya = static_cast<uint16_t>(std::clamp<long>(lroundf(t.ct_cold * 1000.0f), 0, 1000));
  bool turned_on = !last.valid || !last.on;
  bool mode_changed = !last.valid || (last.color_mode != t.color_mode);

  if (t.color_mode) {
    uint16_t h;
    uint8_t s, v_rgb;
    rgb_to_hsv(t.r, t.g, t.b, h, s, v_rgb);
    uint8_t v = static_cast<uint8_t>(std::clamp<long>(lroundf(t.brightness * 100.0f), 1, 100));
    bool hsv_changed = mode_changed || last.hue != h || last.sat != s || last.val != v;
    if (turned_on || hsv_changed) {
      uint8_t pl[16];
      size_t off = 0;
      off = append_dp_bool(pl, off, DP_POWER, true);
      off = append_dp_enum(pl, off, DP_MODE, 1);
      off = append_dp_colour(pl, off, h, s, v);
      this->tx_frame_now_(slot.node_id, slot.local_key, HDR_CTRL, SUB_CMD_SET_DPS, pl, static_cast<uint8_t>(off), true);
    }
    last.hue = h;
    last.sat = s;
    last.val = v;
  } else {
    bool bright_changed = !last.valid || (std::abs(static_cast<int>(bright_tuya) - static_cast<int>(last.bright)) >= 2);
    bool temp_changed = !last.valid || (std::abs(static_cast<int>(temp_tuya) - static_cast<int>(last.temp)) >= 2);

    if (turned_on && !mode_changed && !bright_changed && !temp_changed) {
      uint8_t pl[16];
      uint8_t len = static_cast<uint8_t>(append_dp_bool(pl, 0, DP_POWER, true));
      this->tx_frame_now_(slot.node_id, slot.local_key, HDR_CTRL, SUB_CMD_SET_DPS, pl, len, true);
    } else {
      bool sent_bright = false;
      if (bright_changed || mode_changed || (turned_on && !temp_changed)) {
        uint8_t pl[16];
        size_t off = 0;
        off = append_dp_bool(pl, off, DP_POWER, true);
        off = append_dp_enum(pl, off, DP_MODE, 0);
        off = append_dp_u32(pl, off, DP_BRIGHT, bright_tuya);
        this->tx_frame_now_(slot.node_id, slot.local_key, HDR_CTRL, SUB_CMD_SET_DPS, pl, static_cast<uint8_t>(off),
                            !temp_changed);
        sent_bright = true;
      }
      if (temp_changed) {
#ifdef USE_ESP_IDF
        if (sent_bright) vTaskDelay(pdMS_TO_TICKS(STACK_SETTLE_MS));
#endif
        uint8_t pl[16];
        size_t off = 0;
        if (!sent_bright) {
          off = append_dp_bool(pl, off, DP_POWER, true);
          off = append_dp_enum(pl, off, DP_MODE, 0);
        }
        off = append_dp_u32(pl, off, DP_TEMP, temp_tuya);
        this->tx_frame_now_(slot.node_id, slot.local_key, HDR_CTRL, SUB_CMD_SET_DPS, pl, static_cast<uint8_t>(off),
                            true);
      }
    }
    last.bright = bright_tuya;
    last.temp = temp_tuya;
  }

  last.valid = true;
  last.on = true;
  last.color_mode = t.color_mode;
}

void TuyaBeaconMeshHub::worker_loop_() {
#ifdef USE_ESP_IDF
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

    for (;;) {
      portENTER_CRITICAL(&this->state_mux_);
      bool any = this->has_any_pending_();
      TickType_t age = xTaskGetTickCount() - this->last_update_tick_;
      portEXIT_CRITICAL(&this->state_mux_);
      if (!any) break;
      if (age >= pdMS_TO_TICKS(this->debounce_ms_)) break;
      vTaskDelay(pdMS_TO_TICKS(25));
    }

    portENTER_CRITICAL(&this->state_mux_);
    bool any = this->has_any_pending_();
    portEXIT_CRITICAL(&this->state_mux_);
    if (!any) continue;

    this->pause_scan_();
    esp_ble_gap_config_local_privacy(true);
    vTaskDelay(pdMS_TO_TICKS(PRIVACY_SETTLE_MS));

    for (;;) {
      int work_idx = -1;
      bool do_ping = false;
      LightTarget target;

      portENTER_CRITICAL(&this->state_mux_);
      for (size_t i = 0; i < this->slots_.size(); i++) {
        if (this->slots_[i].has_pending_ping) {
          work_idx = static_cast<int>(i);
          do_ping = true;
          this->slots_[i].has_pending_ping = false;
          break;
        }
        if (this->slots_[i].has_pending_light) {
          work_idx = static_cast<int>(i);
          do_ping = false;
          target = this->slots_[i].pending_light;
          this->slots_[i].has_pending_light = false;
          break;
        }
      }
      portEXIT_CRITICAL(&this->state_mux_);

      if (work_idx < 0) break;
      auto &slot = this->slots_[work_idx];
      if (do_ping) {
        uint8_t pl[1] = {0x01};
        this->tx_frame_now_(slot.node_id, slot.local_key, HDR_PING, SUB_CMD_PING, pl, 1, false);
      } else {
        this->transmit_light_diff_(slot, target);
      }
    }

    vTaskDelay(pdMS_TO_TICKS(STACK_SETTLE_MS));
    esp_ble_gap_config_local_privacy(false);
    vTaskDelay(pdMS_TO_TICKS(40));
    this->save_seq_();
    this->resume_scan_();
  }
#endif
}

void TuyaBeaconMeshHub::prime_tx_power_() {
#ifdef USE_ESP_IDF
  esp_power_level_t pwr = dbm_to_esp_pwr(this->tx_power_dbm_);
  for (int i = 0; i < 250; i++) {
    if (esp_bluedroid_get_status() == ESP_BLUEDROID_STATUS_ENABLED) {
      esp_err_t e1 = esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_DEFAULT, pwr);
      esp_err_t e2 = esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_ADV, pwr);
      ESP_LOGI(TAG, "BLE TX power %d dBm (lvl=%d): default=%s adv=%s", this->tx_power_dbm_, static_cast<int>(pwr),
               esp_err_to_name(e1), esp_err_to_name(e2));
      break;
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
  vTaskDelete(nullptr);
#endif
}

void TuyaBeaconMeshHub::worker_task_trampoline_(void *arg) { static_cast<TuyaBeaconMeshHub *>(arg)->worker_loop_(); }
void TuyaBeaconMeshHub::prime_task_trampoline_(void *arg) { static_cast<TuyaBeaconMeshHub *>(arg)->prime_tx_power_(); }

void TuyaBeaconMeshHub::ensure_worker_() {
#ifdef USE_ESP_IDF
  if (this->worker_task_ == nullptr) {
    xTaskCreate(worker_task_trampoline_, "tuya_beacon", 4096, this, 2, &this->worker_task_);
  }
#endif
}

void TuyaBeaconMeshHub::enqueue_light(int slot_idx, const LightTarget &target) {
#ifdef USE_ESP_IDF
  if (!this->is_ready() || slot_idx < 0 || static_cast<size_t>(slot_idx) >= this->slots_.size()) return;
  if (esp_bluedroid_get_status() != ESP_BLUEDROID_STATUS_ENABLED) return;
  this->ensure_worker_();
  portENTER_CRITICAL(&this->state_mux_);
  this->slots_[slot_idx].pending_light = target;
  this->slots_[slot_idx].has_pending_light = true;
  this->last_update_tick_ = xTaskGetTickCount();
  portEXIT_CRITICAL(&this->state_mux_);
  if (this->worker_task_ != nullptr) xTaskNotifyGive(this->worker_task_);
#endif
}

void TuyaBeaconMeshHub::enqueue_ping(int slot_idx) {
#ifdef USE_ESP_IDF
  if (!this->is_ready() || slot_idx < 0 || static_cast<size_t>(slot_idx) >= this->slots_.size()) return;
  if (esp_bluedroid_get_status() != ESP_BLUEDROID_STATUS_ENABLED) return;
  this->ensure_worker_();
  portENTER_CRITICAL(&this->state_mux_);
  this->slots_[slot_idx].has_pending_ping = true;
  this->last_update_tick_ = xTaskGetTickCount();
  portEXIT_CRITICAL(&this->state_mux_);
  if (this->worker_task_ != nullptr) xTaskNotifyGive(this->worker_task_);
#endif
}

}  // namespace tuya_beacon_mesh
}  // namespace esphome
