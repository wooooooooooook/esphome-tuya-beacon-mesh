#pragma once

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

  float get_setup_priority() const override { return setup_priority::LATE; }

  void setup() override {
    if (this->hub_ != nullptr) {
      this->slot_idx_ = this->hub_->register_node(this->node_id_, this->local_key_);
    }
    this->boot_done_ = true;
  }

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

 protected:
  TuyaBeaconMeshHub *hub_{nullptr};
  uint16_t node_id_{0};
  std::string local_key_{};
  float cold_white_mireds_{153.85f};
  float warm_white_mireds_{370.37f};
  int slot_idx_{-1};
  bool boot_done_{false};
};

}  // namespace tuya_beacon_mesh
}  // namespace esphome
