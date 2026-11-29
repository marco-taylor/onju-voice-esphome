#include "onju_native_selftest.h"
#include "replay.h"
#include "threshold_readback.h"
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
 pref_=global_preferences->make_preference<uint8_t>(0x574E5432,true);
 if(!pref_.load(&saved_) || saved_>2)saved_=0;
 exclusive_boot.store(saved_!=2);
 ESP_LOGI(TAG,"BOOT exclusive=%d saved=%u reset_reason=%u; no automatic test or reboot",audio_blocked(),unsigned(saved_),unsigned(esp_reset_reason()));
}
void SelfTest::dump_config(){ESP_LOGCONFIG(TAG,"STATE exclusive=%d consumed=%u active=%d done=%d task=%d",audio_blocked(),unsigned(saved_),active_.load(),done_.load(),task_.is_created());if(done_.load()&&!active_.load())dump_results();}
void SelfTest::dump_results(){
 ESP_LOGI(TAG,"SUMMARY outcome=%s rate=%d channels=%d chunk=%d words=%d set_status=%d readback_bits=%08x",outcome_,native_rate_,native_channels_,native_chunk_,native_words_,setter_status_,unsigned(readback_bits_));
 for(uint8_t i=0;i<memory_count_;i++){const auto &m=memory_rows_[i];ESP_LOGI(TAG,"SAVED_MEM %s internal=%u largest=%u psram=%u minimum=%u",m.stage,unsigned(m.internal),unsigned(m.largest),unsigned(m.psram),unsigned(m.minimum));}
 for(uint8_t i=0;i<cycle_count_;i++){const auto &r=cycle_rows_[i];ESP_LOGI(TAG,"SAVED_RESULT %s valid=%d detect=%d first_frame=%d stream_ms=%d sample_relative_ms=%d hits=%u last=%d readback_bits=%08x clean_called=%d clean_us=%u",r.name,r.valid,r.hits>0,r.first,r.first<0?-1:(r.first+1)*32,r.first<0?-1:(r.first+1-32)*32,unsigned(r.hits),r.last,unsigned(r.threshold),r.clean_us!=UINT32_MAX,unsigned(r.clean_us));}
}
bool SelfTest::memory(const char *stage,bool guard){
 auto in=heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
 auto large=heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
 auto ps=heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
 if(memory_count_<12)memory_rows_[memory_count_++]={stage,uint32_t(in),uint32_t(large),uint32_t(ps),uint32_t(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT))};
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
  active_.store(false);memory("AFTER_TASK_RELEASE");dump_results();ESP_LOGI(TAG,"TERMINAL HOLD: no productive audio; no reboot");
 }
}
void SelfTest::worker(void *arg){auto *s=static_cast<SelfTest*>(arg);s->run();s->done_.store(true);vTaskSuspend(nullptr);}
void SelfTest::run(){
 outcome_="ABORT";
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
 auto create=[&](const char *stage,const char *after){
  if(!memory(stage,true)){ESP_LOGE(TAG,"ABORT pre-create memory guard");return false;}
  model=wn->create("wn10_alexa",DET_MODE_95);
  memory(after);
  if(!model){ESP_LOGE(TAG,"ABORT native create NULL");return false;}
  const int rate=wn->get_samp_rate(model),channels=wn->get_channel_num(model),chunk=wn->get_samp_chunksize(model),words=wn->get_word_num(model);
  native_rate_=rate;native_channels_=channels;native_chunk_=chunk;native_words_=words;
  ESP_LOGI(TAG,"PRIVATE_FORMAT rate=%d channels=%d chunk=%d words=%d",rate,channels,chunk,words);
  if(rate!=16000 || channels!=1 || chunk!=512 || words!=1){ESP_LOGE(TAG,"ABORT native format mismatch");return false;}
  constexpr float requested=0.5600f;
  const int status=wn->set_det_threshold(model,requested,1);
  const float actual=wn->get_det_threshold(model,1),expected=expected_threshold_readback(requested);
  setter_status_=status;readback_bits_=threshold_bits(actual);
  ESP_LOGI(TAG,"THRESHOLD requested=%.8f expected=%.8f actual=%.8f expected_bits=%08x actual_bits=%08x set_status=%d",requested,expected,actual,unsigned(threshold_bits(expected)),unsigned(threshold_bits(actual)),status);
  if(status!=1 || !threshold_readback_matches(requested,actual)){ESP_LOGE(TAG,"ABORT native threshold readback mismatch");return false;}
  ESP_LOGI(TAG,"PRIVATE model=wn10_alexa mode=DET_MODE_95 requested=%.4f readback=%.8f frame=512",requested,actual);return true;
 };
 auto destroy=[&](){if(model){wn->destroy(model);model=nullptr;memory("AFTER_MODEL_DESTROY");}};
 auto cycle=[&](const char *name,bool require_hit,uint32_t clean_us=UINT32_MAX){
  Cycle result;TickType_t wake=xTaskGetTickCount();
  bool valid=replay(pcm,64320,buffer,[&](int16_t *samples,size_t){
   if(!audio_blocked())return -99;
   int state=wn->detect(model,samples);
   vTaskDelayUntil(&wake,pdMS_TO_TICKS(32));return state;
  },result);
  const float readback=wn->get_det_threshold(model,1);
  valid=valid&&threshold_readback_matches(0.5600f,readback);
  if(cycle_count_<11)cycle_rows_[cycle_count_++]={name,int16_t(result.first),int16_t(result.last),result.hits,valid,threshold_bits(readback),clean_us};
  ESP_LOGI(TAG,"RESULT %s valid=%d detect=%d first_frame=%d hits=%u readback=%.8f",name,valid,result.hits>0,result.first,unsigned(result.hits),readback);
  if(!valid)ESP_LOGE(TAG,"ABORT invalid native state/threshold");
  return valid && (!require_hit || result.hits>0);
 };
 if(ok)ok=create("BEFORE_CONTROL_CREATE","AFTER_CONTROL_CREATE");
 if(ok){ok=cycle("CONTROL",true);memory("AFTER_CONTROL");if(!ok){outcome_="CONTROL_GATE_STOP";ESP_LOGW(TAG,"CONTROL_GATE STOP: no valid DETECT; A/B NOT RUN");}}
 // Latest authorized protocol: reuse the CONTROL instance for all five A cycles.
 // No clean, reload, or destroy/create between CONTROL and A or between A cycles.
 if(ok){const char *names[]={"A1","A2","A3","A4","A5"};for(auto name:names){if(!cycle(name,false)){ok=false;break;}}memory("AFTER_TEST_A");}
 destroy();
 if(ok)ok=create("BEFORE_B_CREATE","AFTER_B_CREATE");
 if(ok){const char *names[]={"B1","B2","B3","B4","B5"};for(int i=0;i<5;i++){
  uint32_t clean_us=UINT32_MAX;
  if(i){auto t=esp_timer_get_time();wn->clean(model);clean_us=uint32_t(esp_timer_get_time()-t);const float actual=wn->get_det_threshold(model,1);ESP_LOGI(TAG,"CLEAN before=%s completed=1 duration_us=%u readback=%.8f return_type=void",names[i],unsigned(clean_us),actual);if(!threshold_readback_matches(0.5600f,actual)){ok=false;ESP_LOGE(TAG,"ABORT clean threshold mismatch");break;}}
  if(!cycle(names[i],false,clean_us)){ok=false;break;}
 }memory("AFTER_TEST_B");}
 destroy();esp_srmodel_deinit(catalog);memory("AFTER_CATALOG_DESTROY");
 if(ok)outcome_="COMPLETE";
 ESP_LOGI(TAG,"FINISH completed=%d exclusive=%d; product never resumed",ok,audio_blocked());
}
}
