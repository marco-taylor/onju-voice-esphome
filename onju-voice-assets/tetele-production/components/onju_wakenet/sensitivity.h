#pragma once
#include <cmath>
namespace esphome::onju_wakenet {
// Relative control, NOT a probability. 50 retains each pinned model's native
// DET_MODE_90 defaults. Endpoints deliberately avoid the native extreme range.
inline bool valid_sensitivity(float value) { return std::isfinite(value) && value>=0 && value<=100 && std::floor(value)==value; }
inline float sensitivity_threshold(int sensitivity, int slot) { return (slot==1?0.6000f:0.5909f)+(50-sensitivity)*0.002f; }
template<class Interface, class Data> bool apply_sensitivity(const Interface *iface, Data *data, int value, bool native_normal_defaults=true) {
  const int a=value==50 && native_normal_defaults?iface->reset_wakenet_threshold(data,1):iface->set_wakenet_threshold(data,1,sensitivity_threshold(value,1));
  const int b=value==50 && native_normal_defaults?iface->reset_wakenet_threshold(data,2):iface->set_wakenet_threshold(data,2,sensitivity_threshold(value,2));
  return a==1 && b==1;
}
}
