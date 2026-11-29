#include "onju_native_selftest.h"
#include "replay.h"
#include "esphome/core/log.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_system.h"
#include <cmath>
extern "C" {
#include "esp_wn_models.h"
#include "model_path.h"
}
namespace esphome::onju_native_selftest {
static const char *const TAG="onju.selftest";
void SelfTest::setup(){
 pref_=global_preferences->make_preference<uint8_t>(0x574E5431,true);
 if(!pref_.load(&saved_) || saved_>2)saved_=0;
 exclusive_boot.store(saved_!=2);
 ESP_LOGI(TAG,"BOOT exclusive=%d saved=%u reset_reason=%u; no automatic test or reboot",audio_blocked(),unsigned(saved_),unsigned(esp_reset_reason()));
}
void SelfTest::dump_config(){ESP_LOGCONFIG(TAG,"STATE exclusive=%d consumed=%u active=%d done=%d task=%d",audio_blocked(),unsigned(saved_),active_.load(),done_.load(),task_.is_created());}
bool SelfTest::memory(const char *stage,bool guard){
 auto in=heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
 auto large=heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
 auto ps=heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
 ESP_LOGI(TAG,"MEM %s internal=%u largest=%u psram=%u minimum=%u",stage,unsigned(in),unsigned(large),unsigned(ps),unsigned(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)));
 return !guard || (in>=131072 && large>=24576 && ps>=4194304);
}
void SelfTest::start_test(){
 if(!audio_blocked() || saved_!=0 || attempted_ || task_.is_created()){ESP_LOGW(TAG,"START rejected: one-shot/exclusive guard");return;}
 attempted_=true;saved_=1;
 if(!pref_.save(&saved_) || !global_preferences->sync()){ESP_LOGE(TAG,"ABORT persistent one-shot latch failed");return;}
 active_.store(true);
 if(!task_.create(worker,"wn_selftest",8192,this,3,false,1)){active_.store(false);ESP_LOGE(TAG,"ABORT temporary task allocation failed");return;}
 ESP_LOGI(TAG,"START accepted private task core=1 priority=3; productive audio HOLD");
}
void SelfTest::arm_normal_boot(){
 if(!audio_blocked() || active_.load() || task_.is_created()){ESP_LOGW(TAG,"RESUME rejected active test");return;}
 uint8_t next=2;if(pref_.save(&next)&&global_preferences->sync()){saved_=next;ESP_LOGI(TAG,"Normal boot armed ONLY for a future separately authorized reboot; current boot remains HOLD");}
 else ESP_LOGE(TAG,"Normal boot permission save failed");
}
void SelfTest::loop(){
 if(done_.load() && task_.is_created() && task_.deallocate()){
  active_.store(false);memory("AFTER_TASK_RELEASE");ESP_LOGI(TAG,"TERMINAL HOLD: no productive audio; no reboot");
 }
}
void SelfTest::worker(void *arg){auto *s=static_cast<SelfTest*>(arg);s->run();s->done_.store(true);vTaskSuspend(nullptr);}
void SelfTest::run(){
 // All allocations and native operations are confined to this finite private task.
 alignas(16) int16_t buffer[FRAME];
 srmodel_list_t *catalog=nullptr;model_iface_data_t *model=nullptr;
 const esp_wn_iface_t *wn=nullptr;bool ok=true;const uint8_t *pcm=nullptr;
 auto u32=[](const uint8_t *p){return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);};
 if(!audio_blocked() || length_!=64398 || memcmp(wav_,"RIFF",4)||memcmp(wav_+8,"WAVE",4)||u32(wav_+4)+8!=length_)ok=false;
 bool fmt=false;
 for(size_t p=12;ok && p+8<=length_;){
  size_t n=u32(wav_+p+4);if(n>length_-p-8){ok=false;break;}
  if(!memcmp(wav_+p,"fmt ",4))fmt=n==16 && wav_[p+8]==1 && wav_[p+9]==0 && wav_[p+10]==1 && wav_[p+11]==0 && u32(wav_+p+12)==16000 && u32(wav_+p+16)==32000 && wav_[p+20]==2 && wav_[p+22]==16;
  if(!memcmp(wav_+p,"data",4)){if(n==64320)pcm=wav_+p+8;else ok=false;}
  p+=8+n+(n&1);
 }
 if(!ok || !fmt || !pcm){ESP_LOGE(TAG,"ABORT sample integrity/format");return;}
 ESP_LOGI(TAG,"SAMPLE official technical alexa.wav PCM=64320 lead=32 data=63 tail=32 frame=512; 96 zeros pad last data frame");
 catalog=srmodel_load(blob_);
 if(!catalog){ESP_LOGE(TAG,"ABORT model catalog allocation");return;}
 wn=esp_wn_handle_from_name("wn10_alexa");
 if(!wn || !wn->create || !wn->detect || !wn->clean || !wn->destroy){ESP_LOGE(TAG,"ABORT native interface");ok=false;}
 auto create=[&](const char *stage){
  if(!memory(stage,true)){ESP_LOGE(TAG,"ABORT pre-create memory guard");return false;}
  model=wn->create("wn10_alexa",DET_MODE_95);
  memory("AFTER_CREATE");
  if(!model){ESP_LOGE(TAG,"ABORT native create NULL");return false;}
  if(wn->get_samp_rate(model)!=16000 || wn->get_channel_num(model)!=1 || wn->get_samp_chunksize(model)!=512 || wn->get_word_num(model)!=1 || wn->set_det_threshold(model,0.5600f,1)!=1 || std::fabs(wn->get_det_threshold(model,1)-0.5600f)>0.00001f){ESP_LOGE(TAG,"ABORT native format/threshold mismatch");return false;}
  ESP_LOGI(TAG,"PRIVATE model=wn10_alexa mode=DET_MODE_95 threshold=%.4f frame=512",wn->get_det_threshold(model,1));return true;
 };
 auto destroy=[&](){if(model){wn->destroy(model);model=nullptr;memory("AFTER_MODEL_DESTROY");}};
 auto cycle=[&](const char *name){
  Cycle result;TickType_t wake=xTaskGetTickCount();
  bool success=replay(pcm,64320,buffer,[&](int16_t *samples,size_t){
   if(!audio_blocked())return -99;
   int state=wn->detect(model,samples);
   vTaskDelayUntil(&wake,pdMS_TO_TICKS(32));return state;
  },result);
  ESP_LOGI(TAG,"RESULT %s valid=%d detect=%d first_frame=%d stream_ms=%d sample_relative_ms=%d hits=%u last_state=%d",name,success,result.hits>0,result.first,result.first<0?-1:(result.first+1)*32,result.first<0?-1:(result.first+1-32)*32,unsigned(result.hits),result.last);
  return success && result.hits>0;
 };
 if(ok)ok=create("BEFORE_CONTROL_CREATE");
 if(ok){ok=cycle("CONTROL");memory("AFTER_CONTROL");if(!ok)ESP_LOGW(TAG,"CONTROL_GATE STOP: no reproducible valid DETECT; A/B NOT RUN");}
 destroy();
 if(ok)ok=create("BEFORE_A_CREATE");
 if(ok){const char *names[]={"A1","A2","A3","A4","A5"};for(auto name:names){
  // Absence of a hit is an A/B result, not a control-gate failure.
  Cycle result;TickType_t wake=xTaskGetTickCount();
  bool valid=replay(pcm,64320,buffer,[&](int16_t *s,size_t){int v=wn->detect(model,s);vTaskDelayUntil(&wake,pdMS_TO_TICKS(32));return v;},result);
  ESP_LOGI(TAG,"RESULT %s valid=%d detect=%d first_frame=%d stream_ms=%d sample_relative_ms=%d hits=%u last_state=%d",name,valid,result.hits>0,result.first,result.first<0?-1:(result.first+1)*32,result.first<0?-1:(result.first+1-32)*32,unsigned(result.hits),result.last);
  if(!valid){ok=false;ESP_LOGE(TAG,"ABORT A invalid native state");break;}
 }}
 destroy();
 if(ok)ok=create("BEFORE_B_CREATE");
 if(ok){const char *names[]={"B1","B2","B3","B4","B5"};for(int i=0;i<5;i++){
  if(i){auto t=esp_timer_get_time();wn->clean(model);auto us=esp_timer_get_time()-t;ESP_LOGI(TAG,"CLEAN before=%s completed=1 duration_us=%u threshold=%.4f return_type=void",names[i],unsigned(us),wn->get_det_threshold(model,1));if(std::fabs(wn->get_det_threshold(model,1)-0.56f)>0.00001f){ok=false;break;}}
  Cycle result;TickType_t wake=xTaskGetTickCount();bool valid=replay(pcm,64320,buffer,[&](int16_t *s,size_t){int v=wn->detect(model,s);vTaskDelayUntil(&wake,pdMS_TO_TICKS(32));return v;},result);
  ESP_LOGI(TAG,"RESULT %s valid=%d detect=%d first_frame=%d stream_ms=%d sample_relative_ms=%d hits=%u last_state=%d",names[i],valid,result.hits>0,result.first,result.first<0?-1:(result.first+1)*32,result.first<0?-1:(result.first+1-32)*32,unsigned(result.hits),result.last);
  if(!valid){ok=false;ESP_LOGE(TAG,"ABORT B invalid native state");break;}
 }}
 destroy();esp_srmodel_deinit(catalog);memory("AFTER_CATALOG_DESTROY");
 ESP_LOGI(TAG,"FINISH completed=%d exclusive=%d; product never resumed",ok,audio_blocked());
}
}
