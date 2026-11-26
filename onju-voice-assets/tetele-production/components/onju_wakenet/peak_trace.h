#pragma once
#include <cstdint>
namespace esphome::onju_wakenet::peak_trace {
#ifdef USE_ONJU_PEAK_TRACE
void operational(); void setup(); void begin(uint32_t); void category(uint32_t); void finish(bool); void destroy_snapshot(bool); void dump();
#else
inline void operational(){} inline void setup(){} inline void begin(uint32_t){} inline void category(uint32_t){} inline void finish(bool){} inline void destroy_snapshot(bool){} inline void dump(){}
#endif
}
