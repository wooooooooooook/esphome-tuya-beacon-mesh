#pragma once

#include <algorithm>
#include <cmath>
#include <string>

#include "esphome/components/light/color_mode.h"
#include "esphome/components/light/light_output.h"
#include "esphome/core/component.h"
#include "tuya_beacon_mesh.h"

namespace esphome {
namespace tuya_beacon_mesh {

class TuyaBeaconLight : public Component, public light::LightOutput {
 public:
  void set_hub(TuyaBeaconMeshHub *hub) { this->hub_ = hub; }
  void set_node_id(uint16_t node_id) { this->node_id_ = node_id; }
  void set_local_key(const std::string &key) { this->local_key_ = key; }
  void set_cold_white_mireds(float mireds) { this->cold_white_mireds_ = mireds; }
  void set_warm_white_mireds(float mireds) { this->warm_white_mireds_ = mireds; }
  void set_power_dp(uint8_t dp) { this->power_dp_ = dp; }
  void set_color_format(const std::string &fmt) { this->color_format_ = (fmt == "6byte_hsv") ? ColorFormat::HSV_6BYTE : ColorFormat::RAW_4BYTE; }
  void set_white_as_color(bool value) { this->white_as_color_ = value; }
  void set_request_ack(bool value) { this->request_ack_ = value; }

  float get_setup_priority() const override { return setup_priority::LATE; }

  void setup() override {
    if (this->hub_ != nullptr) {
      this->slot_idx_ = this->hub_->register_node(this->node_id_, this->local_key_);
      if (this->slot_idx_ >= 0) {
        this->hub_->configure_light(this->slot_idx_, this->power_dp_, this->color_format_ == ColorFormat::HSV_6BYTE ? "6byte_hsv" : "4byte",
                                    this->white_as_color_, this->request_ack_, this);
      }
    }
    this->boot_done_ = true;
  }

  void setup_state(light::LightState *state) override { this->light_state_ = state; }

  light::LightTraits get_traits() override {
    auto traits = light::LightTraits();
    traits.set_supported_color_modes({light::ColorMode::RGB, light::ColorMode::COLOR_TEMPERATURE});
    traits.set_min_mireds(this->cold_white_mireds_);
    traits.set_max_mireds(this->warm_white_mireds_);
    return traits;
  }

  void write_state(light::LightState *state) override {
    if (!this->boot_done_ || this->hub_ == nullptr || this->slot_idx_ < 0) return;

    const auto &vals = state->current_values;
    LightTarget target;
    target.on = vals.is_on();
    target.color_mode = (vals.get_color_mode() == light::ColorMode::RGB);
    target.brightness = vals.get_brightness();

    float warm_k = 1000000.0f / this->warm_white_mireds_;
    float cold_k = 1000000.0f / this->cold_white_mireds_;
    float span_k = (cold_k > warm_k) ? (cold_k - warm_k) : 3800.0f;
    float kelvin = vals.get_color_temperature_kelvin();
    target.ct_cold = (kelvin - warm_k) / span_k;

    target.r = vals.get_red();
    target.g = vals.get_green();
    target.b = vals.get_blue();

    this->hub_->enqueue_light(this->slot_idx_, target);
  }

  // Called from the hub on the ESPHome main loop when a P2 state report
  // (sub-command 0x07) for this light has been decoded.
  void apply_report(const StateReport &report) {
    if (this->light_state_ == nullptr) return;

    light::LightColorValues vals = this->light_state_->remote_values;
    if (report.has_power) vals.set_state(report.on);

    bool want_color = (vals.get_color_mode() == light::ColorMode::RGB);
    if (report.has_mode) want_color = (report.mode == 1);
    if (report.has_colour && !report.has_mode) want_color = (report.sat > 0);

    if (report.has_colour) {
      if (want_color) {
        vals.set_color_mode(light::ColorMode::RGB);
        float s = std::clamp(static_cast<float>(report.sat) / 1000.0f, 0.0f, 1.0f);
        float r, g, b;
        hsv_to_rgb_(report.hue, s, 1.0f, r, g, b);
        vals.set_red(r);
        vals.set_green(g);
        vals.set_blue(b);
        vals.set_color_brightness(1.0f);
        vals.set_brightness(std::clamp(static_cast<float>(report.val) / 1000.0f, 0.0f, 1.0f));
      } else {
        vals.set_color_mode(light::ColorMode::COLOR_TEMPERATURE);
        if (report.has_bright) {
          vals.set_brightness(bright_to_unit_(report.bright));
        } else {
          vals.set_brightness(std::clamp(static_cast<float>(report.val) / 1000.0f, 0.0f, 1.0f));
        }
      }
    } else {
      if (report.has_mode) {
        vals.set_color_mode(want_color ? light::ColorMode::RGB : light::ColorMode::COLOR_TEMPERATURE);
      }
      if (report.has_bright) vals.set_brightness(bright_to_unit_(report.bright));
    }

    if (report.has_temp) {
      float warm_k = 1000000.0f / this->warm_white_mireds_;
      float cold_k = 1000000.0f / this->cold_white_mireds_;
      float span_k = (cold_k > warm_k) ? (cold_k - warm_k) : 3800.0f;
      float fraction = std::clamp(static_cast<float>(report.temp) / 1000.0f, 0.0f, 1.0f);
      vals.set_color_temperature_kelvin(warm_k + span_k * fraction);
    }

    this->light_state_->current_values = vals;
    this->light_state_->remote_values = vals;
    this->light_state_->publish_state();
  }

 protected:
  static float bright_to_unit_(uint16_t bright) {
    float unit = static_cast<float>(bright > 10 ? bright - 10 : 0) / 990.0f;
    return std::clamp(unit, 0.0f, 1.0f);
  }

  static void hsv_to_rgb_(uint16_t hue, float s, float v, float &r, float &g, float &b) {
    float h = static_cast<float>(hue % 360) / 60.0f;
    float c = v * s;
    float x = c * (1.0f - std::fabs(std::fmod(h, 2.0f) - 1.0f));
    float m = v - c;
    float rr = 0.0f, gg = 0.0f, bb = 0.0f;
    if (h < 1.0f) {
      rr = c; gg = x;
    } else if (h < 2.0f) {
      rr = x; gg = c;
    } else if (h < 3.0f) {
      gg = c; bb = x;
    } else if (h < 4.0f) {
      gg = x; bb = c;
    } else if (h < 5.0f) {
      rr = x; bb = c;
    } else {
      rr = c; bb = x;
    }
    r = rr + m;
    g = gg + m;
    b = bb + m;
  }

  TuyaBeaconMeshHub *hub_{nullptr};
  light::LightState *light_state_{nullptr};
  uint16_t node_id_{0};
  std::string local_key_{};
  float cold_white_mireds_{153.85f};
  float warm_white_mireds_{370.37f};
  uint8_t power_dp_{DP_POWER};
  ColorFormat color_format_{ColorFormat::RAW_4BYTE};
  bool white_as_color_{false};
  bool request_ack_{false};
  int slot_idx_{-1};
  bool boot_done_{false};
};

}  // namespace tuya_beacon_mesh
}  // namespace esphome
