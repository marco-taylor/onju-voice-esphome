#include "esp_adf_microphone.h"
#ifdef USE_ONJU_NATIVE_SELFTEST
#include "esphome/components/onju_native_selftest/guard.h"
#endif

#ifdef USE_ESP_IDF

#include "esphome/core/application.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include "esp_log.h"
#include <cmath>

namespace esphome {
namespace esp_adf {

static const char *const TAG = "esp_adf_pipeline.microphone";

bool ADFMicrophone::set_auto_gain(bool enabled) {
  if (!enabled) auto_gain_.disable();
  else if (!auto_gain_.enable()) {
    ESP_LOGE(TAG, "Native Auto Gain initialization failed; manual gain retained");
    return false;
  }
  ESP_LOGI(TAG, "Auto Gain=%s manual_gain_log2=%u; native digital AGC 9dB target=-3dBFS limiter=ON", enabled ? "ON" : "OFF", gain_log2_);
  return true;
}

void ADFMicrophone::measure_levels_(const int16_t *samples, size_t count, bool input) {
  uint64_t square = 0;
  uint32_t peak = 0, clipped = 0;
  for (size_t i = 0; i < count; ++i) {
    const int32_t value = samples[i];
    const uint32_t magnitude = value < 0 ? -value : value;
    square += int64_t(value) * value;
    peak = std::max(peak, magnitude);
    clipped += value == INT16_MIN || value == INT16_MAX;
  }
  // Last delivered callback, not a long-term loudness or effective-gain estimate.
  if (input) { level_input_square_ = square; level_input_count_ = count; }
  else { level_output_square_ = square; level_output_count_ = count; level_peak_ = peak; level_clipped_ = clipped; }
}
float ADFMicrophone::get_input_rms() const { return level_input_count_ ? std::sqrt(double(level_input_square_) / level_input_count_) : NAN; }
float ADFMicrophone::get_output_rms() const { return level_output_count_ ? std::sqrt(double(level_output_square_) / level_output_count_) : NAN; }
float ADFMicrophone::get_clipping_percent() const { return level_output_count_ ? 100.0f * level_clipped_ / level_output_count_ : NAN; }
void ADFMicrophone::process_auto_gain_(int16_t *samples, size_t count) {
  if (auto_gain_.active() && !auto_gain_.process(samples, count)) {
    auto_gain_.disable();
    ESP_LOGE(TAG, "Native Auto Gain processing failed; disabled, manual gain resumes next read");
  }
}

void ADFMicrophone::setup() {
  esp_log_level_set("wifi", ESP_LOG_WARN);
}

void ADFMicrophone::dump_config() {
  esph_log_config(TAG, "ADF-Microphone");
  ADFPipelineController::dump_config();
}

void ADFMicrophone::start() {
#ifdef USE_ONJU_NATIVE_SELFTEST
    if (esphome::onju_native_selftest::audio_blocked()) return;
#endif
  esph_log_d(TAG, "start request while ine state %d", this->state_);
  if ( this->state_ == microphone::STATE_RUNNING){
    return;
  }
  if (this->state_ == microphone::STATE_STOPPED) {
    this->dc_prev_input_ = 0;
    this->dc_prev_output_ = 0;
    auto_gain_.reset_stream();
  }
  pipeline.start();
  this->state_ = microphone::STATE_STARTING;
}

void ADFMicrophone::stop() {
  this->state_ = microphone::STATE_STOPPING;
  pipeline.stop();
}

// Adapt the legacy pull interface to ESPHome's current byte-vector callbacks.
// PCMSink uses a zero-timeout read. Bound each loop so pipeline/other components
// remain responsive, and provide twice the output capacity for 32-bit input.
void ADFMicrophone::loop() {
  ADFPipelineController::loop();
  if (!this->is_running())
    return;
  for (size_t chunk = 0; chunk < 4; ++chunk) {
    alignas(int32_t) int16_t input[512];
    const size_t bytes_read = this->read(input, sizeof(input) / 2);
    if (bytes_read == 0)
      break;
    std::vector<uint8_t> samples(bytes_read);
    memcpy(samples.data(), input, bytes_read);
    this->data_callbacks_.call(samples);
  }
}

// len and return size are both in bytes
size_t ADFMicrophone::read(int16_t *buf, size_t len) {
    len = (len << 1) >> 1;
    if (this->pcm_stream_.get_bits_per_sample() == 32 || this->pcm_stream_.get_bits_per_sample() == 24)
    {
      len = ( len << 2 ) >> 2;
      size_t bytes_read = this->pcm_stream_.stream_read_bytes((char *) buf, len << 1  );
      size_t samples_read = bytes_read / sizeof(int32_t);
      if( samples_read == 0 ){
        return 0;
      }

      std::vector<int16_t> samples;
      uint8_t shift = 16 - (auto_gain_.active() ? 0 : this->gain_log2_);
      samples.resize(samples_read);
      for (size_t i = 0; i < samples_read; i++) {
        const int64_t input = reinterpret_cast<int32_t *>(buf)[i];
        const int64_t output = input - this->dc_prev_input_ + this->dc_prev_output_
                               - (this->dc_prev_output_ >> 10);
        this->dc_prev_input_ = input;
        this->dc_prev_output_ = output;
        int32_t temp = static_cast<int32_t>(output >> shift);
         samples[i] = (int16_t) clamp<int32_t>(temp, INT16_MIN, INT16_MAX );
      }
      memcpy(buf, samples.data(), samples_read * sizeof(int16_t));
      measure_levels_(buf, samples_read, true);
      process_auto_gain_(buf, samples_read);
      measure_levels_(buf, samples_read, false);
      return samples_read * sizeof(int16_t);
    }
    size_t bytes_read = 0;
    bytes_read =  this->pcm_stream_.stream_read_bytes((char *) buf, len);
    if ( bytes_read && this->gain_log2_ > 0 && !auto_gain_.active()){
      size_t samples_read = bytes_read / sizeof(int16_t);
      std::vector<int16_t> samples;
      samples.resize(samples_read);
      for (size_t i = 0; i < samples_read; i++) {
        int32_t temp = (buf)[i] << this->gain_log2_ ;
        samples[i] = (int16_t) clamp<int32_t>(temp, INT16_MIN, INT16_MAX );
      }
      memcpy(buf, samples.data(), samples_read * sizeof(int16_t));
    }

    measure_levels_(buf, bytes_read / sizeof(int16_t), true);
    process_auto_gain_(buf, bytes_read / sizeof(int16_t));
    measure_levels_(buf, bytes_read / sizeof(int16_t), false);
    return bytes_read;
}

void ADFMicrophone::on_pipeline_state_change(PipelineState state) {
  switch (state) {

    case PipelineState::INITIALIZING:
    case PipelineState::PREPARING:
    case PipelineState::STARTING:
      this->state_ = microphone::STATE_STARTING;
      break;
    case PipelineState::RUNNING:
      this->state_ = microphone::STATE_RUNNING;
      break;

    case PipelineState::ABORTING:
    case PipelineState::FINISHING:
      this->state_ = microphone::STATE_STOPPING;
      break;

    case PipelineState::PAUSED:
      ESP_LOGI(TAG, "pipeline paused");
      this->state_ = microphone::STATE_STOPPED;
      break;

    case PipelineState::UNINITIALIZED:
    case PipelineState::CREATED:
    case PipelineState::STOPPED:
      this->state_ = microphone::STATE_STOPPED;
      break;

    case PipelineState::PAUSING:
    case PipelineState::DESTROYING:
      break;
    }
}

}  // namespace esp_adf
}  // namespace esphome
#endif
