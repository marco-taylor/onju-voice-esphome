#include "onju_wakenet.h"
#ifdef USE_ONJU_NATIVE_SELFTEST
#include "esphome/components/onju_native_selftest/guard.h"
#endif
#include "esphome/core/log.h"
#include "esphome/core/hal.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "esp_err.h"
#include <cmath>
#include <algorithm>
#include <cstring>
extern "C" {
#include "esp_afe_sr_models.h"
#include "model_path.h"
}
namespace esphome::onju_wakenet {
static const char *const TAG="onju.wakenet";
static const char *const MODELS[2]={"wn10_alexa","wn10_de_halloesp"};
static void memory(const char *stage){
  ESP_LOGI(TAG,"%s internal=%u min_internal=%u largest=%u psram=%u",stage,
    unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),
    unsigned(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),
    unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),
    unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
}
void WakeNet::diag_trigger(const char *reason){
  // Store static labels, never the caller's temporary script string.
  const char *label="OTHER";
  if(!strcmp(reason,"boot"))label="BOOT"; // Reset reason is logged separately; OTA is not inferred from SW reset.
  else if(!strcmp(reason,"unmute"))label="UNMUTE";
  else if(!strcmp(reason,"va_end")||!strcmp(reason,"va_error"))label="VA_RECOVERY";
  else if(!strcmp(reason,"use_wake_word"))label="USE_WAKE_WORD";
  else if(!strcmp(reason,"ha_connected"))label="HA_CONNECTED";
  else if(!strcmp(reason,"ha_wakeword_selection"))label="HA_WAKEWORD_SELECTION";
  if(start_diag_.generation.load()==2&&!strcmp(label,"VA_RECOVERY"))heap_snapshot(6);
  next_diag_trigger_=label;
}
void WakeNet::diag_context(int va,int desired,bool tts,bool recovery,bool use,bool mute){
  start_diag_.va=va;start_diag_.va_desired=desired;start_diag_.tts=tts;start_diag_.recovery=recovery;start_diag_.use=use;start_diag_.mute=mute;
}
void WakeNet::diag_dump_state(const char *label,const StartDiagnostic &d){
  ESP_LOGI(TAG,"%s gen=%u trigger=%s phase=%s error=%s native=%ld t=%u worker=%d ready=%d",label,unsigned(d.generation.load()),d.trigger.load(),d.phase.load(),d.error.load(),long(d.native.load()),unsigned(d.ms.load()),d.worker.load(),d.ready.load());
  ESP_LOGI(TAG,"%s execution mic_running=%d cancelled=%d stop_requested=%d feed_state=%d",label,d.mic_running.load(),d.cancelled.load(),d.stop_requested.load(),d.feed_state.load());
  ESP_LOGI(TAG,"%s context va=%d va_desired=%d tts=%d recovery=%d use=%d mute=%d listening_desired=%d ns_desired=%d ns_active=%d vad_desired=%d vad_loaded=%d",label,d.va.load(),d.va_desired.load(),d.tts.load(),d.recovery.load(),d.use.load(),d.mute.load(),d.listening_desired.load(),d.ns_desired.load(),d.ns_active.load(),d.vad_desired.load(),d.vad_loaded.load());
  ESP_LOGI(TAG,"%s handles afe=%p afe_gen=%u feed=%p feed_gen=%u fetch_gen=%u fetch_valid=%d fetch_ret=%d wakeup=%d model=%d word=%d",label,reinterpret_cast<void*>(d.handle.load()),unsigned(d.afe_generation.load()),reinterpret_cast<void*>(d.feed_task.load()),unsigned(d.feed_generation.load()),unsigned(d.fetch_generation.load()),d.fetch_valid.load(),d.fetch_result.load(),d.wakeup.load(),d.model_id.load(),d.word_index.load());
  ESP_LOGI(TAG,"%s memory internal=%u min=%u largest=%u psram=%u",label,unsigned(d.free.load()),unsigned(d.min.load()),unsigned(d.largest.load()),unsigned(d.psram.load()));
}
void WakeNet::diag_failure(const char *error,intptr_t native){
  // Preserve the first concrete cause within a generation, including across cleanup.
  if(last_failure_.generation.load()==start_diag_.generation.load()&&strcmp(last_failure_.error.load(),"NONE"))return;
  start_diag_.error=error;start_diag_.native=native;
  start_diag_.free=heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
  start_diag_.min=heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
  start_diag_.largest=heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
  start_diag_.psram=heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
#define COPY_DIAG(field) last_failure_.field.store(start_diag_.field.load())
  COPY_DIAG(generation);COPY_DIAG(ms);COPY_DIAG(trigger);COPY_DIAG(phase);COPY_DIAG(error);COPY_DIAG(native);
  COPY_DIAG(free);COPY_DIAG(min);COPY_DIAG(largest);COPY_DIAG(psram);COPY_DIAG(worker);COPY_DIAG(ready);
  COPY_DIAG(mic_running);COPY_DIAG(cancelled);COPY_DIAG(stop_requested);COPY_DIAG(feed_state);
  COPY_DIAG(va);COPY_DIAG(va_desired);COPY_DIAG(tts);COPY_DIAG(recovery);COPY_DIAG(use);COPY_DIAG(mute);COPY_DIAG(listening_desired);
  COPY_DIAG(ns_desired);COPY_DIAG(ns_active);COPY_DIAG(vad_desired);COPY_DIAG(vad_loaded);
  COPY_DIAG(handle);COPY_DIAG(afe_generation);COPY_DIAG(feed_task);COPY_DIAG(feed_generation);COPY_DIAG(fetch_generation);
  COPY_DIAG(fetch_valid);COPY_DIAG(fetch_result);COPY_DIAG(wakeup);COPY_DIAG(model_id);COPY_DIAG(word_index);
#undef COPY_DIAG
  diag_dump_state("LAST_FAILURE",last_failure_);
}
void WakeNet::diag(const char *event,intptr_t native,bool heap){
  auto &d=start_diag_;d.ms=millis();d.ready=ready_.load();d.worker=int(state_);d.listening_desired=is_enabled();
  d.ns_desired=ns_requested_.load();d.ns_active=ns_applied_.load();d.vad_desired=vad_requested_.load();d.vad_loaded=vad_load_confirmed_.load()?int(vad_loaded_.load()):-1;
  if(heap){d.free=heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);d.min=heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);d.largest=heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);d.psram=heap_caps_get_free_size(MALLOC_CAP_SPIRAM);}
  d.mic_running=source_&&source_->is_running();d.cancelled=cancelled_.load();d.stop_requested=stop_requested_.load();
  if(!strcmp(event,"AFE_START_14_FEED_TASK_CREATE_BEGIN"))d.feed_state=1;
  if(!strcmp(event,"AFE_START_15_FEED_TASK_CREATED")&&d.feed_state.load()<3)d.feed_state=2;
  if(!strcmp(event,"AFE_FEED_TASK_ENTRY"))d.feed_state=3;
  if(!strcmp(event,"AFE_FEED_TASK_EXIT"))d.feed_state=4;
  if(!strcmp(event,"AFE_FEED_TASK_JOINED"))d.feed_state=5;
  // Phase is the last reached marker, never a cleanup or error label.
  if(!strncmp(event,"AFE_START_",10)||!strcmp(event,"START_ENTRY")||!strcmp(event,"STATE_RESET")||!strcmp(event,"CONFIG_BEGIN")||!strcmp(event,"FEED_BUFFER_ALLOC_BEGIN")||!strcmp(event,"AFE_FEED_BUFFER_RESULT")||!strcmp(event,"AFE_FETCH_ENABLED")||!strcmp(event,"GEN_MIC_RUNNING")||!strcmp(event,"GEN_FIRST_PCM")||!strcmp(event,"GEN_FIRST_FEED")||!strcmp(event,"GEN_FIRST_FETCH")||!strcmp(event,"GEN_LISTENING_OPERATIONAL")||!strcmp(event,"AFE_FEED_TASK_ENTRY"))d.phase=event;
  if(!strcmp(event,"AFE_START_11_AFE_HANDLE_VALID")){d.handle=native;d.afe_generation=d.generation.load();}
  if(!strcmp(event,"AFE_START_15_FEED_TASK_CREATED")){d.feed_task=native;d.feed_generation=d.generation.load();}
  if(!strcmp(event,"AFE_HANDLE_DESTROYED"))d.handle=0;
  if(!strcmp(event,"AFE_FEED_TASK_JOINED"))d.feed_task=0;
  if(!strncmp(event,"AFE_ERR_",8)||!strcmp(event,"RETRY_FINAL_ABORT"))diag_failure(event,native);
  if(!strcmp(event,"GEN_LISTENING_OPERATIONAL")){last_failure_.error="NONE";last_failure_.generation=0;}
  // Fixed diagnostics and live logs continue after the bounded boot history fills.
  ESP_LOGI(TAG,"START_DIAG gen=%u trigger=%s event=%s native=%ld ready=%d heap=%u min=%u largest=%u psram=%u",unsigned(d.generation.load()),d.trigger.load(),event,long(native),d.ready.load(),heap?unsigned(d.free.load()):0,heap?unsigned(d.min.load()):0,heap?unsigned(d.largest.load()):0,heap?unsigned(d.psram.load()):0);
  const uint32_t n=diag_count_.fetch_add(1);
  if(n>=64)return;
  auto &e=diag_events_[n];e.event=event;e.ms=millis();e.native=native;e.ready=ready_.load();
  if(heap){e.free=heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);e.min=heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);e.largest=heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);e.psram=heap_caps_get_free_size(MALLOC_CAP_SPIRAM);}
  e.published.store(true,std::memory_order_release);
  ESP_LOGI(TAG,"DIAG %s t=%u native=%ld ready=%d heap=%u min=%u largest=%u psram=%u",event,unsigned(e.ms),long(native),e.ready,unsigned(e.free),unsigned(e.min),unsigned(e.largest),unsigned(e.psram));
}
void WakeNet::dump_diag(){
  diag_dump_state("START_CURRENT",start_diag_);
  diag_dump_state("LAST_FAILURE",last_failure_);
  memory("DIAG current memory");
  for(uint32_t i=0;i<std::min<uint32_t>(diag_count_.load(),64);i++){const auto&e=diag_events_[i];if(e.published.load(std::memory_order_acquire))ESP_LOGCONFIG(TAG,"HISTORY %s t=%u native=%ld ready=%d heap=%u min=%u largest=%u psram=%u",e.event,unsigned(e.ms),long(e.native),e.ready,unsigned(e.free),unsigned(e.min),unsigned(e.largest),unsigned(e.psram));}
}
void WakeNet::setup(){
  mode_boot_=restored_detection_mode(mode_requested_.load());
  diag("READY_INITIAL_FALSE");
  auto info=source_->get_audio_stream_info();
  if(!blob_ || (uintptr_t(blob_)&15) || blob_size_<512 || info.get_sample_rate()!=16000 || info.get_bits_per_sample()!=16 || info.get_channels()!=1){diag("AFE_ERR_SETUP_FORMAT",0,true);mark_failed();return;}
  feed_signal_=xSemaphoreCreateBinaryStatic(&feed_signal_storage_);
  if(!feed_signal_){diag("AFE_ERR_FEED_SIGNAL",0,true);mark_failed();return;}
  preference_=global_preferences->make_preference<uint8_t>(0x574E4132,true);
  uint8_t mask=3;
  if(!preference_.load(&mask)){
    uint8_t prior=0;
    if(global_preferences->make_preference<uint8_t>(0x574E4133,true).load(&prior))mask=prior&3;
    else {bool old=true;if(global_preferences->make_preference<bool>(0x574E4131,true).load(&old))mask=old?1:0;}
  }
  active_mask_=mask<=3?mask:3;
  vad_preference_=global_preferences->make_preference<uint8_t>(0x56414431,true);
  uint8_t vad=0;
  if(vad_preference_.load(&vad)&&vad<=1)vad_requested_=vad;
  vad_boot_loaded_=vad_requested_.load();
  vad_ack_pending_=true;
  ESP_LOGI(TAG,"VAD boot-plan=%s desired=%s; loaded state awaits successful create",YESNO(vad_boot_loaded_),YESNO(vad_requested_.load()));
  ns_preference_=global_preferences->make_preference<uint8_t>(0x4E534E32,true);
  uint8_t ns=1;
  if(ns_preference_.load(&ns)&&ns<=1)ns_requested_=ns;
  ESP_LOGI(TAG,"NS restored requested=%s; publication waits for native confirmation",YESNO(ns_requested_.load()));
  ring_=ring_buffer::RingBuffer::create(16384);
  if(!ring_){diag("AFE_ERR_RING_ALLOC",0,true);mark_failed();return;}
  ota::get_global_ota_callback()->add_global_state_listener(this);
  ESP_LOGI(TAG,"Boot reset=%d blob=%p size=%u aligned16=yes; two WakeNet10 models, two HA assignments",int(esp_reset_reason()),blob_,unsigned(blob_size_));
  source_->add_data_callback([this](const std::vector<uint8_t>&data){
    drop_diag_.pcm_calls++;drop_diag_.pcm_bytes+=data.size();
    if(!accepting_.load() || source_->is_muted())return;
    drop_diag_.eligible++;
    if(!gen_pcm_.exchange(true))diag("GEN_FIRST_PCM",data.size());
    if(audio_bytes_.load()==0)diag("AFE_START_20_FIRST_PCM",data.size());
    uint32_t observed_free=16384;
    if((data.size()&1) || (observed_free=ring_->free())<data.size()){
      if(data.size()&1)drop_diag_.invalid++;else{drop_diag_.full++;diag_ring(observed_free);}
      drops_++;return;
    }
    diag_ring(observed_free);
    const size_t written=ring_->write(const_cast<uint8_t*>(data.data()),data.size());
    if(written!=data.size())drop_diag_.write_short++;
    audio_bytes_+=written;
  });
}
void WakeNet::set_voice_activity_detection(bool enabled){
  const bool changed=vad_requested_.exchange(enabled)!=enabled;
  if(!changed)return;
  if(changed){const uint8_t stored=enabled?1:0;vad_preference_.save(&stored);}
  vad_ack_pending_=true;
  ESP_LOGI(TAG,"VAD desired=%s boot-loaded=%s restart_required=%s; no runtime reconfiguration",YESNO(enabled),YESNO(vad_boot_loaded_),YESNO(is_vad_restart_required()));
}
void WakeNet::set_noise_suppression(bool enabled){
  const bool changed=ns_requested_.exchange(enabled)!=enabled;
  if(!changed&&ns_applied_.load()==int(enabled))return;
  if(changed){
    const uint8_t stored=enabled?1:0;
    ns_preference_.save(&stored); // Existing 60-second Preferences batching; changes only.
  }
  ns_request_version_.fetch_add(1);
  ESP_LOGI(TAG,"NS requested=%s; applies at next feed or AFE initialization",YESNO(enabled));
}
void WakeNet::set_active_words(const std::vector<std::string>&words){
  uint8_t mask=0;
  for(const auto&w:words){
    bool found=false;for(size_t i=0;i<2;i++)if(w==WORD_IDS[i]){mask|=1U<<i;found=true;break;}
    if(!found){ESP_LOGW(TAG,"Unknown wakeword selection rejected");return;}
  }
  if(__builtin_popcount(mask)>2){ESP_LOGW(TAG,"More than two HA assignments rejected");return;}
  if(active_mask_.exchange(mask)==mask)return;
  preference_.save(&mask); // ESPHome Preferences batching unchanged; no cyclic writes.
  stop();if(mask && on_enabled_)on_enabled_();
}
void WakeNet::on_ota_global_state(ota::OTAState state,float progress,uint8_t error,ota::OTAComponent*comp){
  if(state==ota::OTA_STARTED){ota_blocked_=true;stop();}
  else if(state==ota::OTA_ERROR){ota_blocked_=false;if(is_enabled()&&on_enabled_)on_enabled_();}
}
void WakeNet::set_ha_available(bool available){
  const uint32_t old=ha_session_.load();
  if(bool(old&1U)==available)return; // Duplicate events must not invalidate a current handover.
  ha_session_=((old&~3U)+4U)|(old&2U)|(available?1U:0U);
  diag(available?"HA_VA_AVAILABLE":"HA_VA_OFFLINE");
}
bool WakeNet::is_local_listening_healthy(){
  return state_==LISTENING && ready_.load() && accepting_.load() && afe_alive_.load() &&
    !stop_requested_.load() && !cancelled_.load() && !failed_.load() && !(ha_session_.load()&2U) &&
    gen_operational_.load() && first_feed_done_.load() && !feed_done_.load() && source_->is_running() && can_listen_();
}
void WakeNet::start(){
#ifdef USE_ONJU_NATIVE_SELFTEST
    if (esphome::onju_native_selftest::audio_blocked()) return;
#endif
  start_diag_.generation.fetch_add(1);start_diag_.trigger=next_diag_trigger_.exchange("OTHER");start_diag_.phase="START_ENTRY";start_diag_.error="NONE";
  diag("START_ENTRY",0,true);
  if(ota_blocked_.load()||!is_ready()||is_failed()||state_!=STOPPED||!is_enabled()||source_->is_muted()||!can_listen_()){diag("AFE_ERR_START_GUARD",(ota_blocked_.load()?1:0)|(!is_ready()?2:0)|(is_failed()?4:0)|(state_!=STOPPED?8:0)|(!is_enabled()?16:0)|(source_->is_muted()?32:0),true);return;}
  pending_detection_=0;ha_session_.fetch_and(~2U);handover_session_=0;
  gen_pcm_=false;gen_feed_=false;gen_fetch_=false;gen_mic_=false;gen_operational_=false;
  flow_reset();
  early_flow_.reset(start_diag_.generation.load());
  xSemaphoreTake(feed_signal_,0);first_feed_done_=false;
  stop_requested_=false;cancelled_=false;ready_=false;diag("READY_FALSE_NEW_START");done_=false;detected_id_=0;failed_=false;feed_done_=false;ring_->reset();state_=STARTING;diag("STATE_RESET");
  if(!task_.create(worker,"wn_afe_fetch",8192,this,3,false,1)){diag("AFE_ERR_WORKER_TASK",0,true);state_=STOPPED;status_momentary_error("task_alloc",1000);}else diag("AFE_WORKER_TASK_CREATED",reinterpret_cast<intptr_t>(task_.get_handle()));
}
void WakeNet::stop(const char *reason){if(!cancelled_.exchange(true))ESP_LOGI(TAG,"STOP_REQUEST gen=%u reason=%s state=%d ready=%d",unsigned(get_generation()),reason,int(state_),int(ready_.load()));accepting_=false;stop_requested_=true;if(feed_signal_)xSemaphoreGive(feed_signal_);if(state_!=STOPPED)state_=STOPPING;}
void WakeNet::loop(){
  // VAD publishes the persistent next-boot wish; NS still waits for native acknowledgement.
  if(vad_ack_pending_.exchange(false)&&vad_switch_)vad_switch_->publish_state(vad_requested_.load());
  if(ns_ack_pending_.exchange(false)&&ns_switch_&&ns_applied_.load()>=0)ns_switch_->publish_state(ns_applied_.load()==1);
  if(state_==STOPPED)return;
  if(source_->is_running()&&!gen_mic_.exchange(true))diag("GEN_MIC_RUNNING");
  if(source_->is_running()&&gen_feed_.load()&&gen_fetch_.load()&&!gen_operational_.exchange(true)){
    early_flow_.start(uint32_t(esp_timer_get_time()),flow_diag_.feed_success.load(),flow_diag_.fetch_success.load(),heap_context_?heap_context_():UINT64_MAX);
    diag("GEN_LISTENING_OPERATIONAL");
  }
  if(source_->is_running()&&!diag_mic_running_.exchange(true))diag("AFE_START_19_MIC_RUNNING");
  if(source_->is_running()&&feeds_.load()&&inferences_.load()&&!diag_operational_.exchange(true))diag("AFE_START_23_LISTENING_OPERATIONAL");
  if(start_diag_.generation.load()==2&&gen_operational_.load()&&!(heap_claimed_.load()&4U)){
    if(!heap_stable_since_)heap_stable_since_=millis();
    if(uint32_t(millis()-heap_stable_since_)>=30000)heap_snapshot(3);
  }
  if(!is_enabled()||source_->is_muted()||!can_listen_())stop("listening_permission");
  // Commit only on the mainloop: subscription callbacks and handover admission are serialized.
  const uint32_t pending=pending_detection_.exchange(0);
  if(pending){
    uint32_t expected=(pending&~3U)|1U;
    if(!stop_requested_.load() && word_enabled((pending&3U)-1U) && is_local_listening_healthy() &&
       ha_session_.compare_exchange_strong(expected,expected|2U)){
      handover_session_=pending&~3U;detected_id_=pending&3U;stop_requested_=true;
      diag("ONLINE_WAKEWORD_HANDOVER_COMMITTED",detected_id_.load());
    }else{offline_detections_++;diag("WAKEWORD_SESSION_DISCARDED",pending&3U);}
  }
  if(ready_.load()&&state_==STARTING&&!stop_requested_.load()){diag("AFE_START_17_MIC_START_REQUESTED");source_->start();diag("AFE_START_18_MIC_START_RETURNED_VOID",source_->is_running());accepting_=true;state_=LISTENING;}
  if(done_.load()&&task_.deallocate()){
    accepting_=false;source_->stop();state_=STOPPED;
    if(failed_.load())status_momentary_error("afe_start",1000);
    heap_snapshot(start_diag_.generation.load()==2?5:8);
    const int id=detected_id_.exchange(0);
    if(id>=1&&id<=2&&is_handover_current()&&!cancelled_.load()&&word_enabled(id-1)&&!source_->is_muted()&&can_listen_())detected_trigger_.trigger(PHRASES[id-1]);
  }
}
void WakeNet::feeder(void*arg){
  auto*self=static_cast<WakeNet*>(arg);
  const uint32_t flow_generation=self->flow_diag_.generation.load();
  const uint32_t flow_live=++self->flow_diag_.feed_live;
  if(flow_live>self->flow_diag_.feed_peak.load())self->flow_diag_.feed_peak=flow_live;
  self->diag("AFE_FEED_TASK_ENTRY");
  const auto*iface=static_cast<const esp_afe_sr_iface_t*>(self->afe_iface_);
  auto*data=static_cast<esp_afe_sr_data_t*>(self->afe_data_);
  const size_t bytes=self->feed_samples_*sizeof(int16_t);
  self->diag("FEED_BUFFER_ALLOC_BEGIN",0,true);
  auto*frame=static_cast<int16_t*>(heap_caps_malloc(bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
  self->diag("AFE_FEED_BUFFER_RESULT",reinterpret_cast<intptr_t>(frame),true);
  if(!frame){self->diag("AFE_ERR_FEED_BUFFER_ALLOC",0,true);self->failed_=true;self->stop_requested_=true;}
  uint64_t squares=0;int64_t sum=0;uint32_t count=0,clipped=0;int peak=0;bool first_window=true;
  uint32_t ns_last_attempt=UINT32_MAX;
  while(frame&&!self->stop_requested_.load()){
    if(self->drop_diag_.feed_sample.load(std::memory_order_relaxed)&&self->drop_diag_.feed_sample.exchange(false))self->drop_diag_.feed_hwm=uxTaskGetStackHighWaterMark(nullptr);
    if(self->ring_->available()<bytes){vTaskDelay(pdMS_TO_TICKS(2));continue;}
    if(self->ring_->read(frame,bytes,0)!=bytes){self->drop_diag_.short_read++;self->drops_++;continue;}
    // Only this task controls NS once feed starts. No concurrent feed/control or destroy.
    // Native disable returns 0 (not 1); neither operation frees the NS model/state.
    const uint32_t ns_version=self->ns_request_version_.load();
    if(ns_version!=ns_last_attempt){
      ns_last_attempt=ns_version;
      const bool wanted=self->ns_requested_.load();
      if(self->ns_applied_.load()!=int(wanted)){
        const int result=wanted?iface->enable_ns(data):iface->disable_ns(data);
        if(result==int(wanted))self->ns_applied_=result;
        ESP_LOGI(TAG,"NS runtime requested=%s native=%d applied=%d before_feed=%u",YESNO(wanted),result,self->ns_applied_.load(),unsigned(self->feeds_.load()));
        if(result!=int(wanted))ESP_LOGW(TAG,"NS runtime control failed; retaining confirmed state");
        self->ns_ack_pending_=true;
      }
    }
    for(int i=0;i<self->feed_samples_;i++){const int x=frame[i];sum+=x;squares+=int64_t(x)*x;peak=std::max(peak,std::abs(x));clipped+=(x>=32767||x<=-32768);count++;}
    if(data!=self->afe_data_||flow_generation!=self->flow_diag_.generation.load())self->flow_diag_.mismatch++;
    self->flow_diag_.feed_calls++;
    self->drop_diag_.feed_calls++;
    if(self->early_flow_.active.load(std::memory_order_relaxed))self->early_flow_.feed_enter(uint32_t(esp_timer_get_time()));
    const int result=iface->feed(data,frame);
    if(self->early_flow_.active.load(std::memory_order_relaxed))self->early_flow_.feed_exit(uint32_t(esp_timer_get_time()),result,self->flow_diag_.feed_success.load(),self->flow_diag_.fetch_success.load(),self->flow_diag_.ring_last.load());
    if(result<0){self->drop_diag_.feed_negative++;self->diag("AFE_ERR_FEED_NATIVE",result,true);self->failed_=true;self->stop_requested_=true;break;}
    if(result==0){self->flow_diag_.feed_zero++;self->drop_diag_.feed_zero++;self->drops_++;continue;}
    self->flow_diag_.feed_success++;
    if(!self->gen_feed_.exchange(true))self->diag("GEN_FIRST_FEED",result);
    if(self->feeds_.fetch_add(1)==0)self->diag("AFE_START_21_FIRST_AFE_FEED",result);
    self->first_feed_done_=true;xSemaphoreGive(self->feed_signal_);
    // First second, then ten-second aggregates; no per-sample logging or capture.
    if(count>=(first_window?16000U:160000U)){
      const double dc=double(sum)/count,rms2=double(squares)/count;
      ESP_LOGI(TAG,"PCM n=%u dc=%.1f rms=%.1f ac_rms=%.1f peak=%d clip=%u feed=%u fetch=%u drops=%u",unsigned(count),dc,std::sqrt(rms2),std::sqrt(std::max(0.0,rms2-dc*dc)),peak,unsigned(clipped),unsigned(self->feeds_.load()),unsigned(self->inferences_.load()),unsigned(self->drops_.load()));
      if(first_window)memory("AFE first PCM");
      first_window=false;sum=0;squares=0;count=0;clipped=0;peak=0;
    }
  }
  self->flow_diag_.feed_live--;
  if(frame)heap_caps_free(frame);
  self->diag("AFE_FEED_TASK_EXIT",self->stop_requested_.load());self->feed_done_=true;xSemaphoreGive(self->feed_signal_);vTaskSuspend(nullptr);
}
void WakeNet::worker(void*arg){
  auto*self=static_cast<WakeNet*>(arg);
  const uint32_t flow_generation=self->flow_diag_.generation.load();
  const uint32_t flow_live=++self->flow_diag_.fetch_live;
  if(flow_live>self->flow_diag_.fetch_peak.load())self->flow_diag_.fetch_peak=flow_live;
  srmodel_list_t*models=nullptr;afe_config_t*cfg=nullptr;
  const esp_afe_sr_iface_t*iface=nullptr;esp_afe_sr_data_t*data=nullptr;bool feeder_created=false;
  bool wait_for_feed=true,fetch_enabled=false,no_data_reported=false;
  int sensitivity_applied=50;
  self->diag("AFE_START_00_ENTRY",0,true);
  self->diag("AFE_START_01_MODEL_BLOB_FOUND",reinterpret_cast<intptr_t>(self->blob_));
  memory("AFE init begin");
  // ESP-SR 2.6.2/S3 hardware peak: 4096 B INTERNAL, 1600 B DMA.
  // 24 KiB test guard keeps 6x the observed INTERNAL request (20 KiB headroom); total
  // heap/PSRAM and the independent post-create reserve remain unchanged.
  // This is a conservative test guard, not a guarantee against fragmentation.
  self->heap_snapshot(7);
  if(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)<131072 || heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)<24576 || heap_caps_get_free_size(MALLOC_CAP_SPIRAM)<4194304){self->diag("AFE_ERR_MEMORY_PRE",0,true);goto cleanup;}
  self->diag("AFE_START_08_MEMORY_PRECHECK_PASS",0,true);
  if(self->stop_requested_.load()){self->diag("AFE_ERR_CANCELLED_BEFORE_INIT");goto cleanup;}
  models=srmodel_load(self->blob_);
  self->diag("AFE_START_02_MODEL_LOADER_RETURN",reinterpret_cast<intptr_t>(models));
  if(!models||models->num!=4){self->diag("AFE_ERR_MODEL_LOADER",models?models->num:-1,true);goto cleanup;}
  for(int i=0;i<2;i++){if(std::string(models->model_name[i])!=MODELS[i]){self->diag(i==0?"AFE_ERR_ALEXA_MODEL":"AFE_ERR_HALLOESP_MODEL",i,true);goto cleanup;}self->diag(i==0?"AFE_START_03_ALEXA_MODEL_FOUND":"AFE_START_04_HALLOESP_MODEL_FOUND",reinterpret_cast<intptr_t>(models->model_name[i]));}
  if(std::string(models->model_name[2])!="nsnet2"){self->diag("AFE_ERR_NS_MODEL",2,true);goto cleanup;}
  if(std::string(models->model_name[3])!="vadnet1_medium"){self->diag("AFE_ERR_VAD_MODEL",3,true);goto cleanup;}
  self->diag("AFE_VAD_MODEL_FOUND",reinterpret_cast<intptr_t>(models->model_name[3]));
  self->diag("AFE_NS_MODEL_FOUND",reinterpret_cast<intptr_t>(models->model_name[2]));
  self->diag("AFE_START_05_MODEL_METADATA_SLOTS_VALID",models->num);
  self->diag("CONFIG_BEGIN");
  cfg=afe_config_init("M",models,AFE_TYPE_SR,AFE_MODE_LOW_COST);self->diag("AFE_START_06_AFE_CONFIG_RETURN",reinterpret_cast<intptr_t>(cfg));if(!cfg){self->diag("AFE_ERR_AFE_CONFIG",0,true);goto cleanup;}
  // Existing ADF/DC/gain delivers one 16-kHz s16 microphone; no playback reference exists.
  cfg->aec_init=false;cfg->se_init=false;cfg->ns_init=true;cfg->afe_ns_mode=AFE_NS_MODE_NET;cfg->ns_model_name=models->model_name[2];cfg->vad_init=self->vad_boot_loaded_;cfg->vad_model_name=self->vad_boot_loaded_?models->model_name[3]:nullptr;cfg->agc_init=false;
  cfg->wakenet_init=true;cfg->wakenet_model_name=models->model_name[0];cfg->wakenet_model_name_2=models->model_name[1];
  cfg->wakenet_mode=self->mode_boot_==0?DET_MODE_90:DET_MODE_95;cfg->memory_alloc_mode=AFE_MEMORY_ALLOC_MORE_PSRAM;
  cfg->afe_linear_gain=1.0f;cfg->fixed_first_channel=true;cfg->fixed_output_channel=true;cfg->output_playback_channel=false;
  cfg->afe_ringbuf_size=16;cfg->debug_init=false;
  cfg=afe_config_check(cfg);
  if(cfg){self->diag("AFE_CONFIG_FLAGS",(cfg->aec_init?1:0)|(cfg->se_init?2:0)|(cfg->ns_init?4:0)|(cfg->vad_init?8:0)|(cfg->agc_init?16:0)|(cfg->wakenet_init?32:0));self->diag("AFE_INPUT_RATE",cfg->pcm_config.sample_rate);self->diag("AFE_INPUT_COUNTS",(cfg->pcm_config.mic_num<<16)|(cfg->pcm_config.ref_num<<8)|cfg->pcm_config.total_ch_num);}
  if(!cfg || cfg->wakenet_mode!=(self->mode_boot_==0?DET_MODE_90:DET_MODE_95)||cfg->aec_init||cfg->se_init||!cfg->ns_init||cfg->afe_ns_mode!=AFE_NS_MODE_NET||!cfg->ns_model_name||std::string(cfg->ns_model_name)!="nsnet2"||cfg->vad_init!=self->vad_boot_loaded_||(self->vad_boot_loaded_&&(!cfg->vad_model_name||std::string(cfg->vad_model_name)!="vadnet1_medium"))||cfg->agc_init||cfg->pcm_config.mic_num!=1||cfg->pcm_config.ref_num!=0||cfg->pcm_config.total_ch_num!=1||cfg->pcm_config.sample_rate!=16000){self->diag("AFE_ERR_INPUT_FORMAT",0,true);goto cleanup;}
  self->diag("AFE_START_07_INPUT_FORMAT_VALID",cfg->pcm_config.total_ch_num);
  iface=esp_afe_handle_from_config(cfg);self->diag("AFE_INTERFACE_RETURN",reinterpret_cast<intptr_t>(iface));if(!iface){self->diag("AFE_ERR_AFE_INTERFACE",0,true);goto cleanup;}
  self->diag("AFE_START_09_AFE_CREATE_BEGIN",0,true);
  self->heap_snapshot(1);
  data=iface->create_from_config(cfg);self->diag("AFE_CREATE_NATIVE_RETURN",reinterpret_cast<intptr_t>(data),true);if(!data){self->diag("AFE_ERR_AFE_CREATE",0,true);goto cleanup;}
  self->heap_snapshot(2);
  self->diag("AFE_START_10_AFE_CREATE_SUCCESS");self->diag("AFE_START_11_AFE_HANDLE_VALID",reinterpret_cast<intptr_t>(data));
  // Verify both native slots exist; a partially initialized AFE must not claim readiness.
  // Fresh-model defaults are retained, not replaced with application cutoffs.
  if(self->diag_result("AFE_NATIVE_SLOT_1",iface->reset_wakenet_threshold(data,1))!=1 || self->diag_result("AFE_NATIVE_SLOT_2",iface->reset_wakenet_threshold(data,2))!=1){self->diag("AFE_ERR_MODEL_SLOTS",0,true);goto cleanup;}
  // The existing slot reset above preserves the default path exactly.
  sensitivity_applied=self->sensitivity_requested_.load();
  if((sensitivity_applied!=50 || self->mode_boot_==1) && !apply_sensitivity(iface,data,sensitivity_applied,self->mode_boot_==0)){self->diag("AFE_ERR_SENSITIVITY",0,true);goto cleanup;}
  self->sensitivity_applied_=sensitivity_applied;
  ESP_LOGI(TAG,"WN_THRESHOLD applied=%d slots=1,2 mode=%d native_default=%s thresholds=%.4f/%.4f",sensitivity_applied,self->mode_boot_,YESNO(sensitivity_applied==50 && self->mode_boot_==0),sensitivity_threshold(sensitivity_applied,1),sensitivity_threshold(sensitivity_applied,2));
  {
    const bool wanted=self->ns_requested_.load();
    const int result=wanted?iface->enable_ns(data):iface->disable_ns(data);
    if(self->diag_result("AFE_NS_APPLIED_NATIVE",result)!=int(wanted)){self->diag("AFE_ERR_NS_CONTROL",result,true);goto cleanup;}
    self->ns_applied_=result;self->ns_ack_pending_=true;
  }
  {
    // No VAD control API is valid without a VAD instance. A changed HA wish
    // must not alter the boot snapshot, including after Assist/TTS recovery.
    if(self->vad_boot_loaded_){
      const int result=iface->enable_vad(data);
      if(self->diag_result("AFE_VAD_APPLIED_NATIVE",result)!=1){self->diag("AFE_ERR_VAD_CONTROL",result,true);goto cleanup;}
      self->vad_applied_=1;
    }else{
      self->vad_applied_=0;
      self->diag("AFE_VAD_NOT_CREATED",0,true);
    }
  }
  // Both native configuration slots are used; no dynamic model registration.
  memory("AFE two WakeNet10 models loaded");
  self->feed_samples_=iface->get_feed_chunksize(data);
  if(self->feed_samples_<=0||self->feed_samples_>2048||iface->get_feed_channel_num(data)!=1||iface->get_fetch_channel_num(data)!=1||iface->get_samp_rate(data)!=16000||iface->get_fetch_chunksize(data)<=0||iface->get_fetch_chunksize(data)>2048){self->diag("AFE_ERR_FRAME_SIZE",self->feed_samples_,true);goto cleanup;}
  self->diag("AFE_START_12_FRAME_SIZES_VALID",self->feed_samples_);self->diag("AFE_FETCH_CHUNK",iface->get_fetch_chunksize(data));
  ESP_LOGI(TAG,"AFE ready M/16000/s16 feed=%d fetch=%d; IDs 1=Alexa 2=Hallo ESP; WN only",self->feed_samples_,iface->get_fetch_chunksize(data));
  // Keep total/PSRAM reserve. Test 24 KiB contiguous headroom after native create:
  // 6x the identified 4096-B feed stack; full recovery still needs hardware validation.
  if(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)<98304||heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)<24576||heap_caps_get_free_size(MALLOC_CAP_SPIRAM)<2097152){self->diag("AFE_ERR_MEMORY_POST",0,true);goto cleanup;}
  self->diag("AFE_START_13_AFE_BUFFERS_CREATED",0,true);
  self->vad_loaded_=cfg->vad_init;
  self->vad_load_confirmed_=true;
  self->mode_loaded_=self->mode_boot_;
  ESP_LOGI(TAG,"WN_MODE loaded=%d desired=%d; boot-latched for both slots",self->mode_boot_,self->mode_requested_.load());
  self->afe_iface_=iface;self->afe_data_=data;self->afe_alive_=true;
  self->diag("AFE_START_14_FEED_TASK_CREATE_BEGIN");
  if(!self->feed_task_.create(feeder,"wn_afe_feed",4096,self,3,false,0)){self->diag("AFE_ERR_FEED_TASK",0,true);goto cleanup;}
  self->diag("AFE_START_15_FEED_TASK_CREATED",reinterpret_cast<intptr_t>(self->feed_task_.get_handle()),true);
  feeder_created=true;self->ready_=true;self->diag("AFE_START_16_READY_SET_TRUE",0,true);
  while(!self->stop_requested_.load()){
    if(self->drop_diag_.worker_sample.load(std::memory_order_relaxed)&&self->drop_diag_.worker_sample.exchange(false))self->drop_diag_.worker_hwm=uxTaskGetStackHighWaterMark(nullptr);
    // The pinned one-mic AFE reports ESP_FAIL for an incomplete ring-buffer read.
    // Wait for actual successful feed, not elapsed startup time. Stop/feeder exit
    // also wake this semaphore, so cancellation never depends on more audio.
    if(wait_for_feed){
      xSemaphoreTake(self->feed_signal_,portMAX_DELAY);
      if(self->stop_requested_.load())break;
      if(!self->first_feed_done_.load())continue;
      wait_for_feed=false;
      if(!fetch_enabled){self->diag("AFE_FETCH_ENABLED");fetch_enabled=true;}
    }
    xSemaphoreTake(self->feed_signal_,0); // Discard stale feed notification before this read.
    if(data!=self->afe_data_||flow_generation!=self->flow_diag_.generation.load())self->flow_diag_.mismatch++;
    // Sole owner of WakeNet detection/control: no API-thread AFE pointers,
    // no concurrent WakeNet detect, no additional task or lifecycle transition.
    const int sensitivity_wanted=self->sensitivity_requested_.load();
    if(sensitivity_wanted!=sensitivity_applied){
      if(apply_sensitivity(iface,data,sensitivity_wanted,self->mode_boot_==0)){
        sensitivity_applied=sensitivity_wanted;self->sensitivity_applied_=sensitivity_applied;
        ESP_LOGI(TAG,"WN_THRESHOLD runtime applied=%d gen=%u slots=1,2 native_default=%s thresholds=%.4f/%.4f",sensitivity_applied,unsigned(flow_generation),YESNO(sensitivity_applied==50 && self->mode_boot_==0),sensitivity_threshold(sensitivity_applied,1),sensitivity_threshold(sensitivity_applied,2));
      }else{
        apply_sensitivity(iface,data,sensitivity_applied);
        self->diag("AFE_ERR_SENSITIVITY",sensitivity_wanted);self->failed_=true;break;
      }
    }
    self->flow_diag_.fetch_calls++;
    const int64_t begin=esp_timer_get_time();
    if(self->early_flow_.active.load(std::memory_order_relaxed)||!self->early_flow_.begin.load())self->early_flow_.fetch_enter(uint32_t(begin));
    auto*result=iface->fetch_with_delay(data,pdMS_TO_TICKS(100));
    const uint32_t early_end=uint32_t(esp_timer_get_time());
    if(self->early_flow_.active.load(std::memory_order_relaxed)||!self->early_flow_.begin.load())self->early_flow_.fetch_exit(early_end,early_end-uint32_t(begin),result&&result->ret_value>=0,result&&result->ringbuff_free_pct>=0.0f&&result->ringbuff_free_pct<=1.0f?int(result->ringbuff_free_pct*1000.0f):-1);
    self->flow_fetch(result!=nullptr,result?result->ret_value:-1,result?result->ringbuff_free_pct:-1.0f,early_end-uint32_t(begin));
    self->start_diag_.fetch_generation=self->start_diag_.afe_generation.load();
    self->start_diag_.fetch_valid=(result!=nullptr);
    if(result){self->start_diag_.fetch_result=result->ret_value;self->start_diag_.wakeup=int(result->wakeup_state);self->start_diag_.model_id=result->wakenet_model_index;self->start_diag_.word_index=result->wake_word_index;}
    if(!result){self->diag("AFE_ERR_FETCH_HANDLE",0,true);self->failed_=true;break;}
    if(result->ret_value==ESP_FAIL){
      if(!no_data_reported){self->diag("AFE_FETCH_NO_DATA",result->ret_value);no_data_reported=true;}
      wait_for_feed=true;continue; // Re-arm on a new successful feed; never poll empty input.
    }
    if(result->ret_value<0){self->diag("AFE_ERR_FETCH_NATIVE",result->ret_value,true);self->failed_=true;break;}
    const uint32_t elapsed=esp_timer_get_time()-begin;self->inference_total_us_+=elapsed;
    if(elapsed>self->inference_max_us_.load())self->inference_max_us_=elapsed;
    if(!self->gen_fetch_.exchange(true))self->diag("GEN_FIRST_FETCH",result->ret_value);
    if(self->inferences_.fetch_add(1)==0)self->diag("AFE_START_22_FIRST_AFE_FETCH",result->ret_value); // Successful AFE fetch: vendor WakeNet path ran. Includes wait, not pure inference timing.
    // Counters only: no speech gating, logging per frame, or VA audio changes.
    const int vad_state=self->vad_applied_.load()==1?int(result->vad_state):-1;
    if(self->vad_state_.exchange(vad_state)!=vad_state)self->vad_transitions_++;
    if(result->wakeup_state==WAKENET_DETECTED){
      const int id=result->wakenet_model_index;
      ESP_LOGI(TAG,"AFE detection model_id=%d word_index=%d",id,result->wake_word_index);
      if(id<1||id>2||result->wake_word_index!=1){self->diag("AFE_ERR_DETECTION_ID",id,true);self->failed_=true;break;}
      self->diag("GEN_WAKEWORD_DETECTED",id);
      self->detections_++;
      if(self->word_enabled(id-1)){
        const uint32_t session=self->ha_session_.load();
        if(!(session&1U)){self->offline_detections_++;continue;}
        if(!(session&2U)){
          uint32_t empty=0;self->pending_detection_.compare_exchange_strong(empty,(session&~3U)|uint32_t(id));
        }
      }
    }
  }
cleanup:
  if(!self->ready_.load()&&self->cancelled_.load())self->diag("AFE_ERR_CANCELLED",0,true);
  self->afe_alive_=false;
  self->diag("AFE_CLEANUP_ENTRY",self->cancelled_.load(),true);
  self->accepting_=false;self->stop_requested_=true;
  // Keep fetch draining until feed exits; feed can block on a full vendor output ring.
  // No task is deleted while it can access AFE/model memory.
  if(feeder_created){while(!self->feed_done_.load()){if(iface&&data&&self->first_feed_done_.load())iface->fetch_with_delay(data,pdMS_TO_TICKS(100));vTaskDelay(1);}while(!self->feed_task_.deallocate())vTaskDelay(1);self->diag("AFE_FEED_TASK_JOINED");}
  self->afe_data_=nullptr;self->afe_iface_=nullptr;
  if(!self->ready_.load()&&!self->cancelled_.load()){self->failed_=true;ESP_LOGW(TAG,"AFE start failed; no listening claim");}
  if(data&&iface){self->heap_snapshot(4);self->diag("AFE_HANDLE_DESTROY_BEGIN",reinterpret_cast<intptr_t>(data));iface->destroy(data);self->diag("AFE_HANDLE_DESTROYED");}
  if(cfg)afe_config_free(cfg);
  if(models)esp_srmodel_deinit(models);
  self->flow_diag_.fetch_live--;
  memory("AFE stopped");self->ready_=false;self->diag("AFE_CLEANUP_COMPLETE");self->done_=true;vTaskSuspend(nullptr);
}
void WakeNet::diag_ring(uint32_t free_bytes){
  // Sample before the original write/full decision; no extra ring query or history.
  if(free_bytes<drop_diag_.ring_min_free.load())drop_diag_.ring_min_free=free_bytes;
  const uint32_t used=16384-free_bytes;
  if(used>drop_diag_.ring_max.load())drop_diag_.ring_max=used;
}
void WakeNet::heap_capture_regions(uint8_t slot){
  struct WalkContext {WakeNet*self;uint32_t slot,count,last_start;};
  WalkContext context{this,slot,0,0};
  heap_caps_walk(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT,
    [](walker_heap_into_t hi,walker_block_info_t bi,void*opaque)->bool{
      auto&c=*static_cast<WalkContext*>(opaque);
      const uint32_t start=uint32_t(hi.start);
      if(start!=c.last_start){
        c.last_start=start;
        if(c.count>=4){c.self->heap_region_overflow_.fetch_or(1U<<c.slot);return false;}
        auto&r=c.self->heap_regions_[c.slot][c.count++];
        r.start=start;r.end=uint32_t(hi.end);r.caps_min=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
      }
      if(!c.count||c.count>4)return false;
      auto&r=c.self->heap_regions_[c.slot][c.count-1];
      if(bi.used){
        r.allocated_blocks++;
      }else{
        r.free_blocks++;r.free_payload+=bi.size;
        if(bi.size>r.largest_raw){r.largest_raw=bi.size;r.largest_ptr=uint32_t(uintptr_t(bi.ptr));}
      }
      return true;
    },&context);
}
void WakeNet::heap_dump_one(uint8_t id){
  if(!(heap_published_.load(std::memory_order_acquire)&(1U<<(id-1))))return;
  const auto&s=heap_snapshots_[id-1];const auto&i=s.primary;
  ESP_LOGI(TAG,"HEAP_S id=%u gen=%u ms=%u free=%u allocated=%u largest=%u minimum=%u alloc_blocks=%u free_blocks=%u total_blocks=%u",unsigned(id),unsigned(s.generation),unsigned(s.ms),unsigned(i.total_free_bytes),unsigned(i.total_allocated_bytes),unsigned(i.largest_free_block),unsigned(i.minimum_free_bytes),unsigned(i.allocated_blocks),unsigned(i.free_blocks),unsigned(i.total_blocks));
  ESP_LOGI(TAG,"HEAP_CTX id=%u psram=%u tasks=%u status=%u ctx_lo=%u ctx_hi=%u",unsigned(id),unsigned(s.psram),unsigned(s.tasks),unsigned(s.status),unsigned(uint32_t(s.context)),unsigned(uint32_t(s.context>>32)));
  if(id==1||id==7){
    const unsigned slot=id==1?0:1;
    const uint32_t pools[]={MALLOC_CAP_INTERNAL,MALLOC_CAP_8BIT,MALLOC_CAP_DMA};
    for(unsigned n=0;n<3;n++){const auto&i=heap_extra_pools_[slot][n];
      ESP_LOGI(TAG,"HEAP_POOL id=%u caps=0x%x free=%u allocated=%u largest=%u minimum=%u alloc_blocks=%u free_blocks=%u total_blocks=%u",unsigned(id),unsigned(pools[n]),unsigned(i.total_free_bytes),unsigned(i.total_allocated_bytes),unsigned(i.largest_free_block),unsigned(i.minimum_free_bytes),unsigned(i.allocated_blocks),unsigned(i.free_blocks),unsigned(i.total_blocks));
    }
    for(const auto&r:heap_regions_[slot])if(r.start){
      ESP_LOGI(TAG,"HEAP_R id=%u start=0x%08x end=0x%08x caps_min=0x%x free_payload=%u largest_raw=%u free_blocks=%u alloc_blocks=%u largest_ptr=0x%08x",unsigned(id),unsigned(r.start),unsigned(r.end),unsigned(r.caps_min),unsigned(r.free_payload),unsigned(r.largest_raw),unsigned(r.free_blocks),unsigned(r.allocated_blocks),unsigned(r.largest_ptr));
    }
  }
}
void WakeNet::heap_snapshot(uint8_t id){
  if(id<1||id>8)return;
  const uint32_t gen=start_diag_.generation.load();
  if((id<=5&&gen!=2)||(id==6&&gen!=2)||(id>=7&&gen!=3))return;
  const uint32_t bit=1U<<(id-1);if(heap_claimed_.fetch_or(bit)&bit)return;
  auto&s=heap_snapshots_[id-1];s.ms=millis();s.generation=id==6?3:gen;
  heap_caps_get_info(&s.primary,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
  s.psram=heap_caps_get_free_size(MALLOC_CAP_SPIRAM);s.tasks=uxTaskGetNumberOfTasks();
  s.status=(ready_.load()?1U:0U)|(source_->is_running()?2U:0U)|(afe_data_?4U:0U)|(flow_diag_.feed_live.load()<<8)|(flow_diag_.fetch_live.load()<<16);
  s.context=heap_context_?heap_context_():UINT64_MAX;
  if(id==1||id==7){
    const unsigned slot=id==1?0:1;
    const uint32_t pools[]={MALLOC_CAP_INTERNAL,MALLOC_CAP_8BIT,MALLOC_CAP_DMA};
    for(unsigned n=0;n<3;n++)heap_caps_get_info(&heap_extra_pools_[slot][n],pools[n]);
    heap_capture_regions(slot);
  }
  // Publish only. Formatting/replay happens from existing dump_config, not native create.
  heap_published_.fetch_or(bit,std::memory_order_release);
}
void WakeNet::early_dump(){
  auto&e=early_flow_;if(e.reported||!e.begin.load()||uint32_t(esp_timer_get_time())-e.begin.load()<5200000U)return;
  e.active=false;e.reported=true;
  ESP_LOGI(TAG,"EARLY_META gen=%u begin_us=%u first_enter_us=%u pre_feed=%u pre_fetch=%u outside_max_us=%u decline_us=%u zero_us=%u zero_feed=%u zero_fetch=%u zero_ring=%u state_bytes=%u ctx_begin=%llu ctx_end=%llu",unsigned(e.generation.load()),unsigned(e.begin.load()),unsigned(e.first_enter.load()),unsigned(e.pre_feed.load()),unsigned(e.pre_fetch.load()),unsigned(e.outside_max.load()),unsigned(e.decline_us.load()),unsigned(e.zero_us.load()),unsigned(e.zero_feed.load()),unsigned(e.zero_fetch.load()),unsigned(e.zero_ring.load()),unsigned(sizeof(e)),(unsigned long long)e.context_begin,(unsigned long long)(heap_context_?heap_context_():UINT64_MAX));
  for(unsigned i=0;i<25;i++){const auto&b=e.buckets[i];const uint32_t r=b.ring.load();ESP_LOGI(TAG,"EARLY gen=%u bucket=%u fc=%u fo=%u fz=%u xc=%u xo=%u rmin=%u rmax=%u sum_us=%u max_us=%u gap_us=%u",unsigned(e.generation.load()),i,unsigned(b.feed_calls.load()),unsigned(b.feed_ok.load()),unsigned(b.feed_zero.load()),unsigned(b.fetch_calls.load()),unsigned(b.fetch_ok.load()),unsigned(r&65535U),unsigned(r>>16),unsigned(b.sum_us.load()),unsigned(b.max_us.load()),unsigned(b.gap_us.load()));}
}
void WakeNet::flow_reset(){
  auto&f=flow_diag_;f.generation=start_diag_.generation.load();f.since_ms=millis();
  f.feed_calls=0;f.feed_success=0;f.feed_zero=0;f.fetch_calls=0;f.fetch_success=0;f.fetch_no_data=0;
  f.fetch_sum_us=0;f.fetch_max_us=0;f.fetch_long=0;
  f.ring_first=UINT32_MAX;f.ring_last=UINT32_MAX;f.ring_min=1000;f.ring_max=0;f.ring_samples=0;
  // Live/peak/mismatch counts survive generations so stale workers cannot be hidden by reset.
}
void WakeNet::flow_fetch(bool valid,int status,float free_pct,uint32_t elapsed){
  auto&f=flow_diag_;f.fetch_sum_us+=elapsed;
  if(elapsed>f.fetch_max_us.load())f.fetch_max_us=elapsed;
  if(elapsed>32000)f.fetch_long++;
  if(valid&&status>=0)f.fetch_success++;
  if(valid&&status==ESP_FAIL)f.fetch_no_data++;
  if(valid&&free_pct>=0.0f&&free_pct<=1.0f){
    const uint32_t p=uint32_t(free_pct*1000.0f);
    if(f.ring_samples.load()==0)f.ring_first=p;
    f.ring_last=p;if(p<f.ring_min.load())f.ring_min=p;if(p>f.ring_max.load())f.ring_max=p;
    f.ring_samples++;
  }
}
void WakeNet::dump_config(){
  early_dump(); // Publish retained five-second buckets once, even if API connected late.
  for(uint8_t id=1;id<=8;id++)heap_dump_one(id);
  ESP_LOGI(TAG,"HA_LOCAL available=%u session=%u committed=%u pending=%u discarded=%u healthy=%u",unsigned(is_ha_available()),unsigned(ha_session_.load()>>2),unsigned(bool(ha_session_.load()&2U)),unsigned(pending_detection_.load()&3U),unsigned(offline_detections_.load()),unsigned(is_local_listening_healthy()));
  ESP_LOGI(TAG,"HEAP_STORAGE snapshots=%u regions=%u overflow_mask=%u",unsigned(sizeof(heap_snapshots_)),unsigned(sizeof(heap_regions_)),unsigned(heap_region_overflow_.load()));
  const auto&f=flow_diag_;
  ESP_LOGI(TAG,"FLOW gen=%u ms=%u since=%u feed_calls=%u feed_ok=%u feed_zero=%u fetch_calls=%u fetch_ok=%u no_data=%u",unsigned(f.generation.load()),unsigned(millis()),unsigned(f.since_ms.load()),unsigned(f.feed_calls.load()),unsigned(f.feed_success.load()),unsigned(f.feed_zero.load()),unsigned(f.fetch_calls.load()),unsigned(f.fetch_success.load()),unsigned(f.fetch_no_data.load()));
  ESP_LOGI(TAG,"FLOW_RING gen=%u first=%u last=%u min=%u max=%u samples=%u unit=permille_free",unsigned(f.generation.load()),unsigned(f.ring_first.load()),unsigned(f.ring_last.load()),unsigned(f.ring_min.load()),unsigned(f.ring_max.load()),unsigned(f.ring_samples.load()));
  ESP_LOGI(TAG,"FLOW_TIME gen=%u sum_us=%u max_us=%u over32ms=%u feed_live=%u fetch_live=%u feed_peak=%u fetch_peak=%u mismatch=%u state_bytes=%u",unsigned(f.generation.load()),unsigned(f.fetch_sum_us.load()),unsigned(f.fetch_max_us.load()),unsigned(f.fetch_long.load()),unsigned(f.feed_live.load()),unsigned(f.fetch_live.load()),unsigned(f.feed_peak.load()),unsigned(f.fetch_peak.load()),unsigned(f.mismatch.load()),unsigned(sizeof(flow_diag_)));
  // Tasks sample their own stacks, avoiding races with task teardown. Values shown
  // are from the previous request; dump again after tasks had an opportunity to run.
  drop_diag_.feed_sample=true;drop_diag_.worker_sample=true;
  ESP_LOGI(TAG,"DROP_DIAG total=%u invalid=%u full=%u short_read=%u feed_zero=%u write_short=%u",unsigned(drops_.load()),unsigned(drop_diag_.invalid.load()),unsigned(drop_diag_.full.load()),unsigned(drop_diag_.short_read.load()),unsigned(drop_diag_.feed_zero.load()),unsigned(drop_diag_.write_short.load()));
  ESP_LOGI(TAG,"DROP_PCM calls=%u bytes=%u eligible=%u accepted_bytes=%u",unsigned(drop_diag_.pcm_calls.load()),unsigned(drop_diag_.pcm_bytes.load()),unsigned(drop_diag_.eligible.load()),unsigned(audio_bytes_.load()));
  ESP_LOGI(TAG,"DROP_FEED calls=%u success=%u zero=%u negative=%u",unsigned(drop_diag_.feed_calls.load()),unsigned(feeds_.load()),unsigned(drop_diag_.feed_zero.load()),unsigned(drop_diag_.feed_negative.load()));
  ESP_LOGI(TAG,"DROP_RING sampled_max_fill=%u sampled_min_free=%u capacity=16384",unsigned(drop_diag_.ring_max.load()),unsigned(drop_diag_.ring_min_free.load()));
  ESP_LOGI(TAG,"DROP_STACK feed_hwm=%u worker_hwm=%u snapshot_caller_hwm=%u units=bytes state_bytes=%u",unsigned(drop_diag_.feed_hwm.load()),unsigned(drop_diag_.worker_hwm.load()),unsigned(uxTaskGetStackHighWaterMark(nullptr)),unsigned(sizeof(DropDiagnostics)));
  dump_diag();
  ESP_LOGCONFIG(TAG,"VAD desired=%s load_confirmed=%s boot_loaded=%s active=%d restart_required=%s state=%d transitions=%u; changes apply after device restart",YESNO(vad_requested_.load()),YESNO(is_vad_load_confirmed()),YESNO(is_vad_boot_loaded()),vad_applied_.load(),YESNO(is_vad_restart_required()),vad_state_.load(),unsigned(vad_transitions_.load()));
  ESP_LOGCONFIG(TAG,"WN mode desired=%d loaded=%d restart_required=%s",mode_requested_.load(),mode_loaded_.load(),YESNO(is_detection_mode_restart_required()));
  ESP_LOGCONFIG(TAG,"WN sensitivity requested=%d applied=%d; 50=native model defaults",sensitivity_requested_.load(),sensitivity_applied_.load());
  ESP_LOGCONFIG(TAG,"NS requested=%s confirmed=%d; runtime bypass retains allocations",YESNO(ns_requested_.load()),ns_applied_.load());
  ESP_LOGCONFIG(TAG,"AFE WakeNet10 Alexa + Hallo ESP + NSNet2; blob=%u mask=%u listening=%s PCM=%u feed=%u fetch=%u detect=%u drops=%u fetch_wait_max_us=%u",unsigned(blob_size_),unsigned(active_mask_.load()),YESNO(is_detecting_wake_word()),unsigned(audio_bytes_.load()),unsigned(feeds_.load()),unsigned(inferences_.load()),unsigned(detections_.load()),unsigned(drops_.load()),unsigned(inference_max_us_.load()));
}
}
