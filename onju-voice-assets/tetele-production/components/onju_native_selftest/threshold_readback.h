#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
namespace esphome::onju_native_selftest {
static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559 && std::numeric_limits<float>::digits==24,
              "Pinned WakeNet threshold semantics require IEEE-754 binary32");
inline uint32_t threshold_bits(float value){uint32_t bits;std::memcpy(&bits,&value,sizeof(bits));return bits;}
// ESP-SR bb552f1a559396a17681299cb3e199a0f1a4520a, WakeNetX::set_det_threshold:
// clamps to binary32 0x3ecccccd .. 0x3f7ff972, stores nominal in table +168,
// and nominal * binary32(0x3f7df3b6) in table +164. Getter reads table +164.
// Hex literals encode those exact bits; no decimal approximation or tolerance.
inline float expected_threshold_readback(float requested){
 constexpr float lower=0x1.99999ap-2f; // 0.4000000059604644775390625
 constexpr float upper=0x1.fff2e4p-1f; // 0.99989998340606689453125
 if(requested<lower)requested=lower;
 if(requested>upper)requested=upper;
 // Volatile prevents host constant folding: target uses the same native mul.s
 // binary32 instruction/FPU rounding as the setter in this task. No integer
 // quantization/truncation and no fixed decimal step are present in that setter.
 volatile float scale=0x1.fbe76cp-1f; // 0.99199998378753662109375
 volatile float result=requested*scale;
 return result;
}
inline bool threshold_readback_matches(float requested,float actual){
 return std::isfinite(requested) && std::isfinite(actual) &&
        threshold_bits(actual)==threshold_bits(expected_threshold_readback(requested));
}
}
