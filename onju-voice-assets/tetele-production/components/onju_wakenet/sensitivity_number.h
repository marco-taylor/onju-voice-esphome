#pragma once
#include "onju_wakenet.h"
#include "esphome/components/number/number.h"
namespace esphome::onju_wakenet {
class SensitivityNumber final : public number::Number, public Component {
 public:
  void set_parent(WakeNet *parent){parent_=parent;}
  void setup() override {
    // Separate schema/key: never import legacy microWakeWord sensitivity.
    preference_=global_preferences->make_preference<float>(0x574E5331);
    float value=50,restored;
    if(preference_.load(&restored)&&valid_sensitivity(restored))value=restored;
    parent_->set_sensitivity(int(value));publish_state(value);
  }
  float get_setup_priority() const override {return setup_priority::DATA;}
 protected:
  void control(float value) override {
    if(!valid_sensitivity(value)){publish_state(float(parent_->get_sensitivity()));return;}
    if(int(value)!=parent_->get_sensitivity()){
      parent_->set_sensitivity(int(value));preference_.save(&value);
    }
    publish_state(value);
  }
  WakeNet *parent_{nullptr};ESPPreferenceObject preference_;
};
}
