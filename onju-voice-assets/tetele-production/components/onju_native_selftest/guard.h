#pragma once
#include <atomic>
namespace esphome::onju_native_selftest {
// Defaults to HOLD before any component setup; changes only during early setup.
inline std::atomic<bool> exclusive_boot{true};
inline bool audio_blocked(){return exclusive_boot.load();}
}
