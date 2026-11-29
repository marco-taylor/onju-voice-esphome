#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
namespace esphome::onju_native_selftest {
constexpr size_t FRAME=512, SILENCE=32, DATA_FRAMES=63, CYCLE_FRAMES=127;
struct Cycle {int first{-1};uint16_t hits{0};int last{0};};
inline bool frame(const uint8_t *pcm,size_t bytes,size_t index,int16_t *out){
 if(bytes!=64320 || index>=CYCLE_FRAMES)return false;
 memset(out,0,FRAME*sizeof(int16_t));
 if(index>=SILENCE && index<SILENCE+DATA_FRAMES){
  size_t offset=(index-SILENCE)*FRAME*2;
  size_t n=bytes-offset;if(n>FRAME*2)n=FRAME*2;
  memcpy(out,pcm+offset,n);
 }
 return true;
}
// Callback is the native detect call, followed by paced yielding; never stop at first hit.
template<class Detect> bool replay(const uint8_t *pcm,size_t bytes,int16_t *buffer,Detect detect,Cycle &r){
 for(size_t i=0;i<CYCLE_FRAMES;i++){
  if(!frame(pcm,bytes,i,buffer))return false;
  int state=detect(buffer,i);r.last=state;
  if(state<0)return false;
  if(state>0){if(state!=1)return false;if(r.first<0)r.first=i;++r.hits;}
 }
 return true;
}
}
