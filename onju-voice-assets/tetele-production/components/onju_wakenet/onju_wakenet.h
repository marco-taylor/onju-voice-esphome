#pragma once
#include "esphome/core/component.h"
#include "esphome/core/automation.h"
#include "esphome/core/preferences.h"
#include "esphome/components/onju_wakenet/pinned_task.h"
#include "esphome/components/ota/ota_backend.h"
#include "esphome/components/microphone/microphone_source.h"
#include "esphome/components/ring_buffer/ring_buffer.h"
#include "esphome/components/switch/switch.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_heap_caps.h"
#include <atomic>
#include "early_flow.h"
#include "sensitivity.h"
#include "detection_mode.h"
#include <functional>
namespace esphome::onju_wakenet {
class WakeNet final : public Component, public ota::OTAGlobalStateListener {
 public:
  inline static constexpr const char *WORD_IDS[2]={"alexa","hallo_esp"};
  inline static constexpr const char *PHRASES[2]={"Alexa","Hallo ESP"};
  // Diagnostic-only bounded boot history; no lifecycle decisions use these fields.
  void diag(const char *event, intptr_t native=0, bool heap=false);
  int diag_result(const char *event,int value){diag(event,value);return value;}
  void dump_diag();
  // Fixed-size diagnostics only. No field below controls the audio lifecycle.
  void diag_trigger(const char *reason);
  void diag_context(int va,int desired,bool tts,bool recovery,bool use,bool mute);
  struct StartDiagnostic {
    std::atomic<uint32_t> generation{0},ms{0},free{0},min{0},largest{0},psram{0},afe_generation{0},feed_generation{0},fetch_generation{0};
    std::atomic<const char *> trigger{"OTHER"},phase{"NONE"},error{"NONE"};
    std::atomic<intptr_t> native{0},handle{0},feed_task{0};
    std::atomic<int> worker{0},ready{0},mic_running{0},cancelled{0},stop_requested{0},feed_state{0},va{-1},va_desired{-1},tts{0},recovery{0},use{0},mute{0},listening_desired{0},ns_desired{1},ns_active{-1},vad_desired{0},vad_loaded{0},fetch_valid{0},fetch_result{0},wakeup{0},model_id{0},word_index{0};
  };
  void diag_failure(const char *error,intptr_t native);
  void diag_dump_state(const char *label,const StartDiagnostic &d);
  StartDiagnostic start_diag_,last_failure_;
  std::atomic<const char *> next_diag_trigger_{"OTHER"};
  std::atomic<bool> gen_pcm_{false},gen_feed_{false},gen_fetch_{false},gen_mic_{false},gen_operational_{false};
  bool diag_ready()const{return ready_.load();}
  void setup() override;void loop() override;void dump_config() override;
  void on_ota_global_state(ota::OTAState,float,uint8_t,ota::OTAComponent *) override;
  float get_setup_priority() const override { return setup_priority::AFTER_WIFI; }
  void set_model_blob(const uint8_t *data,size_t size){blob_=data;blob_size_=size;}
  void set_microphone_source(microphone::MicrophoneSource *p){source_=p;}
  void set_can_listen(std::function<bool()> fn){can_listen_=std::move(fn);}
  void set_on_enabled(std::function<void()> fn){on_enabled_=std::move(fn);}
  void set_active_words(const std::vector<std::string> &words);
  void set_noise_suppression(bool enabled);
  void set_voice_activity_detection(bool enabled);
  bool is_vad_restart_required()const{return vad_load_confirmed_.load() && vad_requested_.load()!=vad_loaded_.load();}
  bool is_vad_load_confirmed()const{return vad_load_confirmed_.load();}
  bool is_vad_boot_loaded()const{return vad_load_confirmed_.load() && vad_loaded_.load();}
  void set_vad_switch(switch_::Switch *value){vad_switch_=value;}
  void set_noise_suppression_switch(switch_::Switch *value){ns_switch_=value;}
  void set_enabled(bool enabled){set_active_words(enabled?std::vector<std::string>{"alexa"}:std::vector<std::string>{});}
  bool word_enabled(size_t index)const{return index<2 && (active_mask_.load()&(1U<<index));}
  bool is_enabled()const{return active_mask_.load()!=0;}
  void set_heap_context(std::function<uint64_t()> fn){heap_context_=std::move(fn);}
  void heap_snapshot(uint8_t id);
  // Mainloop-only subscription events; never retain an APIConnection pointer.
  void set_ha_available(bool available);
  bool is_ha_available()const{return ha_session_.load()&1U;}
  bool is_handover_current()const{const uint32_t s=ha_session_.load();return (s&3U)==3U && (s&~3U)==handover_session_;}
  bool is_local_listening_healthy();
  void set_detection_mode(int value){if(valid_detection_mode(value))mode_requested_=value;}
  int get_detection_mode()const{return mode_requested_.load();}
  int get_loaded_detection_mode()const{return mode_loaded_.load();}
  bool is_detection_mode_restart_required()const{return detection_mode_restart_required(mode_requested_.load(),mode_loaded_.load());}
  void set_sensitivity(int value){sensitivity_requested_=value;}
  int get_sensitivity()const{return sensitivity_requested_.load();}
  void start();void stop(const char *reason="external");
  uint32_t get_generation()const{return start_diag_.generation.load();}
  bool stop_owned(uint32_t generation,const char *reason){if(get_generation()!=generation)return false;stop(reason);return true;}
  bool is_recovery_ready(uint32_t generation){return get_generation()==generation && is_local_listening_healthy() && gen_pcm_.load() && flow_diag_.generation.load()==generation && flow_diag_.feed_live.load()==1 && flow_diag_.fetch_live.load()==1 && flow_diag_.feed_success.load()>0 && flow_diag_.fetch_success.load()>0 && flow_diag_.mismatch.load()==0;}
  bool is_running()const{return state_!=STOPPED;}
  bool is_detecting_wake_word()const{return state_==LISTENING && accepting_.load();}
  uint32_t get_received_audio_bytes()const{return audio_bytes_.load();}
  uint32_t get_successful_inferences()const{return inferences_.load();}
  Trigger<std::string> *get_wake_word_detected_trigger(){return &detected_trigger_;}
 protected:
  // Bits 0=VA subscribed, 1=handover committed; upper bits identify the subscription epoch.
  std::atomic<uint32_t> ha_session_{0},pending_detection_{0},offline_detections_{0};
  std::atomic<bool> afe_alive_{false};
  uint32_t handover_session_{0};
  struct HeapSnapshot {
    multi_heap_info_t primary{};
    uint32_t ms{0},generation{0},psram{0},tasks{0},status{0};
    uint64_t context{UINT64_MAX};
  } heap_snapshots_[8]{};
  struct HeapRegion {
    uint32_t start{0},end{0},caps_min{0},free_payload{0},largest_raw{0},free_blocks{0},allocated_blocks{0};
    uint32_t largest_ptr{0};
  } heap_regions_[2][4]{};
  multi_heap_info_t heap_extra_pools_[2][3]{};
  static_assert(sizeof(HeapSnapshot)*8+sizeof(HeapRegion)*8+sizeof(multi_heap_info_t)*6+sizeof(std::function<uint64_t()>)+16<1024,"Heap diagnosis state must stay below1KiB");
  std::function<uint64_t()> heap_context_;
  std::atomic<uint32_t> heap_claimed_{0},heap_published_{0},heap_region_overflow_{0};
  uint32_t heap_stable_since_{0};
  void heap_capture_regions(uint8_t slot);
  void heap_dump_one(uint8_t id);
  // Boot-scoped scalar diagnostics; never used for lifecycle decisions.
  struct DropDiagnostics {
    std::atomic<uint32_t> invalid{0},full{0},short_read{0},feed_zero{0};
    std::atomic<uint32_t> pcm_calls{0},pcm_bytes{0},eligible{0},write_short{0};
    std::atomic<uint32_t> feed_calls{0},feed_negative{0};
    std::atomic<uint32_t> ring_max{0},ring_min_free{16384};
    std::atomic<uint32_t> feed_hwm{UINT32_MAX},worker_hwm{UINT32_MAX};
    std::atomic<bool> feed_sample{true},worker_sample{true};
  } drop_diag_;
  // Per-generation counters only; uint32 sums wrap modulo 2^32 (window deltas <71 min).
  struct FlowDiagnostics {
    std::atomic<uint32_t> generation{0},since_ms{0},feed_calls{0},feed_success{0},feed_zero{0};
    std::atomic<uint32_t> fetch_calls{0},fetch_success{0},fetch_no_data{0},fetch_sum_us{0},fetch_max_us{0},fetch_long{0};
    std::atomic<uint32_t> ring_first{UINT32_MAX},ring_last{UINT32_MAX},ring_min{1000},ring_max{0},ring_samples{0};
    std::atomic<uint32_t> feed_live{0},fetch_live{0},feed_peak{0},fetch_peak{0},mismatch{0};
  } flow_diag_;
  std::atomic<int> mode_requested_{0},mode_loaded_{-1};
  int mode_boot_{0};
  std::atomic<int> sensitivity_requested_{50},sensitivity_applied_{-1};
  EarlyFlow early_flow_;
  void early_dump();
  void flow_reset();
  void flow_fetch(bool valid,int status,float free_pct,uint32_t elapsed);
  void diag_ring(uint32_t free_bytes);
  struct DiagEvent { const char *event; uint32_t ms; intptr_t native; uint32_t free,min,largest,psram; bool ready; std::atomic<bool> published{false}; };
  DiagEvent diag_events_[64]{};
  std::atomic<uint32_t> diag_count_{0};
  std::atomic<bool> diag_mic_running_{false},diag_operational_{false};
  static void worker(void *arg);static void feeder(void *arg);
  enum State{STOPPED,STARTING,LISTENING,STOPPING}state_{STOPPED};
  const uint8_t *blob_{nullptr};size_t blob_size_{0};
  microphone::MicrophoneSource *source_{nullptr};
  std::function<bool()> can_listen_;std::function<void()> on_enabled_;
  std::shared_ptr<ring_buffer::RingBuffer> ring_;PinnedTask task_,feed_task_;
  ESPPreferenceObject preference_;std::atomic<uint8_t> active_mask_{1};
  ESPPreferenceObject vad_preference_;
  switch_::Switch *vad_switch_{nullptr};
  std::atomic<bool> vad_requested_{false},vad_ack_pending_{false};
  std::atomic<int> vad_applied_{-1},vad_state_{-1};
  // Captured once in setup; every AFE create in this boot uses this snapshot.
  bool vad_boot_loaded_{false};
  // Boot creation plan above is frozen. Publication below requires a real,
  // validated native create; failed first create must never claim loaded VAD.
  std::atomic<bool> vad_load_confirmed_{false},vad_loaded_{false};
  std::atomic<uint32_t> vad_transitions_{0};
  ESPPreferenceObject ns_preference_;
  switch_::Switch *ns_switch_{nullptr};
  std::atomic<bool> ns_requested_{true},ns_ack_pending_{false};
  std::atomic<int> ns_applied_{-1};
  std::atomic<uint32_t> ns_request_version_{0};
  std::atomic<bool> ota_blocked_{false},stop_requested_{false},cancelled_{false},ready_{false},done_{false},accepting_{false},failed_{false},feed_done_{false};
  std::atomic<uint32_t> audio_bytes_{0},inferences_{0},drops_{0},feeds_{0},detections_{0},inference_total_us_{0},inference_max_us_{0};
  std::atomic<int> detected_id_{0};
  StaticSemaphore_t feed_signal_storage_;
  SemaphoreHandle_t feed_signal_{nullptr};
  std::atomic<bool> first_feed_done_{false};
  // Only published before feeder creation, and cleared after its task is joined.
  const void *afe_iface_{nullptr};void *afe_data_{nullptr};int feed_samples_{0};
  Trigger<std::string> detected_trigger_;
};
class NoiseSuppressionSwitch final : public switch_::Switch {
 public:
  void set_parent(WakeNet *parent){parent_=parent;parent_->set_noise_suppression_switch(this);}
 protected:
  void write_state(bool value) override {parent_->set_noise_suppression(value);}
  WakeNet *parent_{nullptr};
};
class VoiceActivityDetectionSwitch final : public switch_::Switch {
 public:
  void set_parent(WakeNet *parent){parent_=parent;parent_->set_vad_switch(this);}
 protected:
  void write_state(bool value) override {parent_->set_voice_activity_detection(value);}
  WakeNet *parent_{nullptr};
};
template<typename... Ts>class StartAction:public Action<Ts...>{public:explicit StartAction(WakeNet*p):parent_(p){}void play(const Ts &...x)override{parent_->start();}protected:WakeNet*parent_;};
template<typename... Ts>class StopAction:public Action<Ts...>{public:explicit StopAction(WakeNet*p):parent_(p){}void play(const Ts &...x)override{parent_->stop();}protected:WakeNet*parent_;};
}
