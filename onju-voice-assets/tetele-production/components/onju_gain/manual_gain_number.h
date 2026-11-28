#pragma once
#include "esphome/core/component.h"
#include "esphome/core/preferences.h"
#include "esphome/components/number/number.h"
#include "esphome/components/adf_pipeline/microphone/esp_adf_microphone.h"

namespace esphome::onju_gain {
class ManualGainNumber final : public number::Number, public Component {
 public:
  void set_microphone(esp_adf::ADFMicrophone *microphone) { microphone_ = microphone; }
  void setup() override;
  float get_setup_priority() const override { return setup_priority::HARDWARE; }
  bool is_editable() const { return microphone_ && !microphone_->is_auto_gain_active(); }
 protected:
  void control(float value) override;
  esp_adf::ADFMicrophone *microphone_{nullptr};
  ESPPreferenceObject preference_;
  float manual_value_{3.0f};
};
}  // namespace esphome::onju_gain
