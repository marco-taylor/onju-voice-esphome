#pragma once
#include <atomic>
#include <cstdint>
namespace esphome::onju_wakenet {
// Diagnostic only. Single feed writer / single fetch writer; atomic fields also
// permit mainloop publication. No allocation, logging, heap query or RTOS call.
struct EarlyFlow {
  struct Bucket {
    std::atomic<uint32_t> feed_calls{0},feed_ok{0},feed_zero{0},fetch_calls{0},fetch_ok{0};
    std::atomic<uint32_t> ring{1000U},sum_us{0},max_us{0},gap_us{0}; // ring: min low16, max high16
  } buckets[25];
  std::atomic<uint32_t> begin{0},generation{0},first_enter{0},last_return{0},last_success{0},outside_max{0};
  std::atomic<uint32_t> pre_feed{0},pre_fetch{0},zero_us{UINT32_MAX},zero_feed{0},zero_fetch{0},zero_ring{UINT32_MAX},decline_us{UINT32_MAX};
  std::atomic<bool> active{false};
  std::atomic<bool> reported{false}; // mainloop only; reset only after old workers joined
  uint64_t context_begin{UINT64_MAX};
  static void peak(std::atomic<uint32_t>&p,uint32_t v){if(v>p.load(std::memory_order_relaxed))p.store(v,std::memory_order_relaxed);}
  void reset(uint32_t gen){
    active=false;begin=0;generation=gen;first_enter=0;last_return=0;last_success=0;outside_max=0;
    pre_feed=0;pre_fetch=0;zero_us=UINT32_MAX;zero_feed=0;zero_fetch=0;zero_ring=UINT32_MAX;decline_us=UINT32_MAX;reported=false;context_begin=UINT64_MAX;
    for(auto&b:buckets){b.feed_calls=0;b.feed_ok=0;b.feed_zero=0;b.fetch_calls=0;b.fetch_ok=0;b.ring=1000;b.sum_us=0;b.max_us=0;b.gap_us=0;}
  }
  void start(uint32_t now,uint32_t feed,uint32_t fetch,uint64_t context){pre_feed=feed;pre_fetch=fetch;context_begin=context;begin=now;active=true;}
  Bucket*at(uint32_t now){if(!active.load(std::memory_order_relaxed))return nullptr;const uint32_t dt=now-begin.load();if(dt>=5000000U){active=false;return nullptr;}return &buckets[dt/200000U];}
  void feed_enter(uint32_t now){if(auto*b=at(now))b->feed_calls++;}
  void feed_exit(uint32_t now,int result,uint32_t feed,uint32_t fetch,uint32_t ring){
    if(auto*b=at(now)){
      if(result>0)b->feed_ok++;
      if(result==0){b->feed_zero++;if(zero_us.load()==UINT32_MAX){zero_feed=feed;zero_fetch=fetch;zero_ring=ring;zero_us=now-begin.load();}}
    }
  }
  void fetch_enter(uint32_t now){
    if(!first_enter.load())first_enter=now;
    if(auto*b=at(now)){b->fetch_calls++;const uint32_t prev=last_return.load();if(prev)peak(outside_max,now-prev);}
  }
  void fetch_exit(uint32_t now,uint32_t elapsed,bool success,int ring_free){
    const uint32_t previous=last_success.load();
    if(auto*b=at(now)){
      b->sum_us+=elapsed;peak(b->max_us,elapsed);
      if(success){b->fetch_ok++;if(previous)peak(b->gap_us,now-previous);}
      if(ring_free>=0&&ring_free<=1000){const uint32_t v=uint32_t(ring_free),old=b->ring.load();b->ring= (v<(old&65535U)?v:(old&65535U)) | ((v>(old>>16)?v:(old>>16))<<16);
        if(v<937&&decline_us.load()==UINT32_MAX)decline_us=now-begin.load();}
    }
    last_return=now;if(success)last_success=now;
  }
};
static_assert(sizeof(EarlyFlow)<1024,"Early flow diagnostic state must remain below 1 KiB");
}
