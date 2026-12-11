#pragma once

#include "esphome/components/sensor/sensor.h"
#include "esphome/core/component.h"
#include "tuya_beacon_mesh.h"

namespace esphome {
namespace tuya_beacon_mesh {

class TuyaBeaconSeqSensor : public sensor::Sensor, public PollingComponent {
 public:
  void set_hub(TuyaBeaconMeshHub *hub) { this->hub_ = hub; }

  void update() override {
    if (this->hub_ != nullptr) {
      this->publish_state(this->hub_->get_sequence());
    }
  }

 protected:
  TuyaBeaconMeshHub *hub_{nullptr};
};

}  // namespace tuya_beacon_mesh
}  // namespace esphome
