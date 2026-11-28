#include "manual_gain_number.h"
#include "esphome/core/log.h"
#include <cmath>

namespace esphome::onju_gain {
static constexpr const char *TAG = "onju.gain";
static bool valid_gain(float value) { return std::isfinite(value) && value >= 0 && value <= 5 && std::floor(value) == value; }

void ManualGainNumber::setup() {
  // Same entity name/hash and float preference as the previous TemplateNumber.
  // Restore even if Auto Gain was restored ON: this sets only the manual cache.
  preference_ = make_entity_preference<float>();
  float restored;
  if (preference_.load(&restored) && valid_gain(restored)) manual_value_ = restored;
  microphone_->set_gain_log2(static_cast<uint8_t>(manual_value_));
  publish_state(manual_value_);
}

void ManualGainNumber::control(float value) {
  // Called for every NumberCall, including raw API commands. Never apply, save
  // or optimistically publish an attempted new value while automatic mode owns
  // the effective gain. Re-send the saved value to correct optimistic clients.
  if (!is_editable() || !valid_gain(value)) {
    ESP_LOGW(TAG, "Manual gain write rejected; Auto Gain active or invalid value; saved gain retained");
    publish_state(manual_value_);
    return;
  }
  if (manual_value_ != value) {
    manual_value_ = value;
    microphone_->set_gain_log2(static_cast<uint8_t>(value));
    preference_.save(&manual_value_);
  }
  publish_state(manual_value_);
}
}  // namespace esphome::onju_gain
