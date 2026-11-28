#pragma once

#ifdef USE_ESP_IDF

#include "esphome/components/microphone/microphone.h"

#include "../adf_pipeline_controller.h"
#include "../adf_audio_sinks.h"
#include "native_auto_gain.h"

namespace esphome {
namespace esp_adf {

class ADFMicrophone : public microphone::Microphone, public ADFPipelineController {
 public:
  // Pipeline implementations
  void append_own_elements() { add_element_to_pipeline((ADFPipelineElement *) &(this->pcm_stream_)); }
  const std::string get_name() {return "ADFMicrophone";}

  // ESPHome-Component implementations
  float get_setup_priority() const override { return esphome::setup_priority::LATE; }
  void setup() override;
  void dump_config() override;
  void loop() override;

  // Microphone implementation
  void start() override;
  void stop() override;
  // Legacy PCM conversion helper; ESPHome 2026 publishes audio via callbacks.
  size_t read(int16_t *buf, size_t len);

  // additional setup
  void set_gain_log2( uint8_t gain_log2){this->gain_log2_ = gain_log2;}
  bool set_auto_gain(bool enabled);
  bool is_auto_gain_active() const { return auto_gain_.active(); }
  uint8_t get_manual_gain_log2() const { return gain_log2_; }
  float get_input_rms() const;
  float get_output_rms() const;
  uint32_t get_output_peak() const { return level_peak_; }
  float get_clipping_percent() const;
 protected:
  void process_auto_gain_(int16_t *samples, size_t count);
  void measure_levels_(const int16_t *samples, size_t count, bool input);
  NativeAutoGain auto_gain_;
  uint64_t level_input_square_{0}, level_output_square_{0};
  uint32_t level_input_count_{0}, level_output_count_{0}, level_peak_{0}, level_clipped_{0};
  void on_pipeline_state_change(PipelineState state) override;

  // Same rmeissn DC recurrence in raw-sample units; int64 avoids overflow.
  int64_t dc_prev_input_{0};
  int64_t dc_prev_output_{0};
  uint8_t gain_log2_{0};
  PCMSink pcm_stream_;
};

}  // namespace esp_adf
}  // namespace esphome

#endif
