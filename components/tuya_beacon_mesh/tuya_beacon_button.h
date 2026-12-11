#pragma once

#include <string>

#include "esphome/components/button/button.h"
#include "esphome/core/component.h"
#include "tuya_beacon_mesh.h"

namespace esphome {
namespace tuya_beacon_mesh {

class TuyaBeaconPingButton : public button::Button, public Component {
 public:
  void set_hub(TuyaBeaconMeshHub *hub) { this->hub_ = hub; }
  void set_node_id(uint16_t node_id) { this->node_id_ = node_id; }
  void set_local_key(const std::string &key) { this->local_key_ = key; }

  float get_setup_priority() const override { return setup_priority::LATE; }

  void setup() override {
    if (this->hub_ != nullptr) {
      this->slot_idx_ = this->hub_->register_node(this->node_id_, this->local_key_);
    }
  }

 protected:
  void press_action() override {
    if (this->hub_ != nullptr && this->slot_idx_ >= 0) {
      this->hub_->enqueue_ping(this->slot_idx_);
    }
  }

  TuyaBeaconMeshHub *hub_{nullptr};
  uint16_t node_id_{0};
  std::string local_key_{};
  int slot_idx_{-1};
};

}  // namespace tuya_beacon_mesh
}  // namespace esphome
