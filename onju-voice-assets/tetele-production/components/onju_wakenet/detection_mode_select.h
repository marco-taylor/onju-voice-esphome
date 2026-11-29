#pragma once
#include "onju_wakenet.h"
#include "esphome/components/select/select.h"
namespace esphome::onju_wakenet {
class DetectionModeSelect final : public select::Select, public Component {
 public:
  void set_parent(WakeNet *parent){parent_=parent;}
  void setup() override {
    preference_=global_preferences->make_preference<uint8_t>(0x574E4D31);
    uint8_t restored=0;preference_.load(&restored);
    const int mode=restored_detection_mode(restored);
    parent_->set_detection_mode(mode);publish_state(mode==0?"Normal":"Aggressiv");
  }
  float get_setup_priority() const override {return setup_priority::DATA;}
 protected:
  void control(const std::string &value) override {
    if(value!="Normal" && value!="Aggressiv")return;
    const uint8_t mode=value=="Aggressiv"?1:0;
    if(parent_->get_detection_mode()!=mode){parent_->set_detection_mode(mode);preference_.save(&mode);}
    publish_state(value);
  }
  WakeNet *parent_{nullptr};ESPPreferenceObject preference_;
};
}
