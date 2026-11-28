#pragma once

#include "esp_agc.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>

// Pinned ESP-SR 2.6.2 esp_agc.c.obj forwards exactly these arguments. Its
// esp_agc_open() ignores Create's error and calls Init with a null handle on
// OOM. Use the same native factory/init, but check both results first.
// No allocator interception and no replacement DSP implementation.
extern "C" {
int WebRtcAgc_Create(void **handle);
int WebRtcAgc_Init(void *handle, int32_t minimum, int32_t maximum,
                  int16_t mode, uint32_t sample_rate);
}

namespace esphome::esp_adf {
// ESP-SR 2.6.2 accepts exactly 10 ms at 16 kHz. Preserve callback sizes by
// streaming through two fixed frames; ON adds one 10-ms frame of latency.
// No gain estimator: all gain decisions and limiting belong to native AGC.
class NativeAutoGain {
 public:
  ~NativeAutoGain() { disable(); }
  bool enable() {
    if (handle_) return true;
    if (WebRtcAgc_Create(&handle_) != 0 || !handle_) {
      if (handle_) esp_agc_close(handle_);
      handle_ = nullptr;
      return false;
    }
    if (WebRtcAgc_Init(handle_, 0, 255, AGC_MODE_2, 16000) != 0) {
      esp_agc_close(handle_);
      handle_ = nullptr;
      return false;
    }
    // Manufacturer AFE defaults: 9-dB compression, -3-dBFS target. Limiter ON.
    set_agc_config(handle_, 9, 1, 3);
    reset_stream();
    return true;
  }
  void disable() {
    if (handle_) esp_agc_close(handle_);
    handle_ = nullptr;
    reset_stream();
  }
  bool active() const { return handle_ != nullptr; }
  void reset_stream() {
    position_ = 0;
    std::fill_n(input_, FRAME, 0);
    std::fill_n(output_, FRAME, 0);
  }
  bool process(int16_t *samples, size_t count) {
    if (!handle_) return false;
    for (size_t i = 0; i < count; ++i) {
      input_[position_] = samples[i];
      samples[i] = output_[position_];
      if (++position_ == FRAME) {
        position_ = 0;
        if (esp_agc_process(handle_, input_, output_, FRAME, 16000) < 0) {
          // Keep the stream bounded if native processing rejects a frame;
          // caller disables AGC and reports the failure once, no retry loop.
          std::copy_n(input_, FRAME, output_);
          return false;
        }
      }
    }
    return true;
  }
 private:
  static constexpr size_t FRAME = 160;
  void *handle_{nullptr};
  size_t position_{0};
  int16_t input_[FRAME]{};
  int16_t output_[FRAME]{};
};
}  // namespace esphome::esp_adf
