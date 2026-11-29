from pathlib import Path
import subprocess,json
ROOT=Path(__file__).resolve().parents[1]
out=ROOT/'.cache/wakenet-tests/lifecycle';inc=out/'include';inc.mkdir(parents=True,exist_ok=True)
common=r'''
#pragma once
#include <cstdint>
#include <cstddef>
#include <functional>
#include <memory>
#include <vector>
#include <string>
#include <algorithm>
#include <cstring>
#include <cstdlib>
#include <atomic>
#include <cassert>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <chrono>
#include <map>
#include <tuple>
inline unsigned uxTaskGetStackHighWaterMark(void*){return 1024;} // Host fixture only.
inline size_t heap_free=210000,heap_largest=140000,psram_free=8000000;
inline int creates=0,destroys=0,loads=0,frees=0,detects=0,allocs=0;
inline int input_rate=16000,input_channels=1,input_samples=128;
inline constexpr int ESP_FAIL=-1;
inline constexpr uint32_t portMAX_DELAY=UINT32_MAX;
inline constexpr int pdTRUE=1;
struct StaticSemaphore_t{std::mutex mutex;std::condition_variable cv;bool signaled=false;};
using SemaphoreHandle_t=StaticSemaphore_t*;
inline SemaphoreHandle_t xSemaphoreCreateBinaryStatic(StaticSemaphore_t*p){return p;}
inline int xSemaphoreGive(SemaphoreHandle_t p){std::lock_guard<std::mutex>g(p->mutex);p->signaled=true;p->cv.notify_one();return pdTRUE;}
inline int xSemaphoreTake(SemaphoreHandle_t p,uint32_t ticks){std::unique_lock<std::mutex>l(p->mutex);if(ticks==portMAX_DELAY)p->cv.wait(l,[&]{return p->signaled;});if(!p->signaled)return 0;p->signaled=false;return pdTRUE;}
inline std::atomic<int> fetch_invocations{0},injected_fetch_error{0},feed_result{1};inline bool null_fetch=false;
inline int vad_enable_result=1,vad_disable_result=0,vad_enables=0,vad_disables=0;
inline std::vector<bool> created_vad;
inline int ns_enable_result=1,ns_disable_result=0,ns_enables=0,ns_disables=0;
inline int detect_result=1;inline bool fail_create=false,can_deallocate=true;
inline std::atomic<int> target_id{1},feed_count{0},fetch_count{0},adds{0};inline int add_result=3;inline bool bad_format=false,missing_model=false;
inline std::function<void()> delay_hook;
#define MALLOC_CAP_INTERNAL 1
#define MALLOC_CAP_SPIRAM 2
#define MALLOC_CAP_8BIT 4
#define MALLOC_CAP_DMA 8
struct multi_heap_info_t{uint32_t total_free_bytes,total_allocated_bytes,largest_free_block,minimum_free_bytes,allocated_blocks,free_blocks,total_blocks;};
struct walker_heap_into_t{intptr_t start,end;};struct walker_block_info_t{void*ptr;size_t size;bool used;};
inline unsigned heap_info_reads=0,heap_walks=0,heap_walk_regions=1;
inline unsigned uxTaskGetNumberOfTasks(){return 7;}
inline void heap_caps_get_info(multi_heap_info_t*i,uint32_t){heap_info_reads++;*i={uint32_t(heap_free),1234,uint32_t(heap_largest),12345,10,3,13};}
inline void heap_caps_walk(uint32_t,bool(*cb)(walker_heap_into_t,walker_block_info_t,void*),void*o){heap_walks++;for(unsigned n=0;n<heap_walk_regions;n++){walker_heap_into_t h{intptr_t(0x1000+n*0x10000),intptr_t(0x9000+n*0x10000)};for(auto b:std::vector<walker_block_info_t>{{(void*)0x1010,100,false},{(void*)0x1100,128,true},{(void*)0x1200,2000,false},{(void*)0x2000,64,true}})if(!cb(h,b,o))break;}}
inline size_t heap_caps_get_free_size(int c){return (c&MALLOC_CAP_INTERNAL)?heap_free:psram_free;}
inline size_t heap_caps_get_largest_free_block(int){return heap_largest;}
inline void* heap_caps_malloc(size_t n,int caps){assert(caps&MALLOC_CAP_SPIRAM);allocs++;return std::malloc(n);}
inline void heap_caps_free(void*p){std::free(p);}
inline int64_t esp_timer_get_time(){return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();}
inline uint32_t millis(){return uint32_t(esp_timer_get_time()/1000);}
inline int esp_reset_reason(){return 1;}
inline size_t heap_caps_get_minimum_free_size(int c){return heap_caps_get_free_size(c);}
inline int pdMS_TO_TICKS(int x){return x;}
inline void vTaskDelay(int){std::this_thread::sleep_for(std::chrono::milliseconds(1));}
inline void vTaskSuspend(void*){}
#define ESP_LOGI(...)
#define ESP_LOGW(...)
#define ESP_LOGCONFIG(...)
#define YESNO(x) ((x)?"YES":"NO")
namespace esphome {
namespace ota {enum OTAState {OTA_STARTED,OTA_ERROR};class OTAComponent{};struct OTAGlobalStateListener{virtual void on_ota_global_state(OTAState,float,uint8_t,OTAComponent*)=0;};struct Callback{void add_global_state_listener(OTAGlobalStateListener*){}};inline Callback cb;inline Callback*get_global_ota_callback(){return &cb;}}
namespace switch_ {class Switch{public:bool state=false,has_state=false;int publications=0;void publish_state(bool value){state=value;has_state=true;publications++;}void control(bool value){write_state(value);}protected:virtual void write_state(bool)=0;};}
namespace setup_priority{constexpr float AFTER_WIFI=200;}
class Component{public:bool ready=true,failed=false;void enable_loop(){}void disable_loop(){}virtual void setup(){}virtual void loop(){}virtual void dump_config(){}virtual float get_setup_priority()const{return 0;}bool is_ready()const{return ready;}bool is_failed()const{return failed;}void mark_failed(){failed=true;}void status_momentary_error(const char*,int){}};
class StaticTask{std::thread t;public:void* get_handle(){return this;}bool create(void(*f)(void*),const char*,int,void*p,int,bool){assert(!t.joinable());t=std::thread(f,p);return true;}bool deallocate(){if(!can_deallocate)return false;if(t.joinable())t.join();return true;}};
inline std::map<uint32_t,uint8_t> stored;inline int saves=0;struct ESPPreferenceObject{uint32_t key=0;template<typename T>bool load(T*p){if(!stored.count(key))return false;*p=stored[key];return true;}template<typename T>bool save(T*p){stored[key]=*p;saves++;return true;}};
struct Pref{template<typename T>ESPPreferenceObject make_preference(uint32_t key,bool){return {key};}};inline Pref prefs;inline Pref*global_preferences=&prefs;
template<typename...Ts>struct Trigger{int calls=0;std::string last;void trigger(Ts...v){calls++;if constexpr(sizeof...(Ts)>0)last=std::get<0>(std::make_tuple(v...));}};
template<typename...Ts>struct Action{virtual void play(const Ts &...)=0;};
namespace microphone{struct Info{int get_sample_rate(){return 16000;}int get_bits_per_sample(){return 16;}int get_channels(){return 1;}};class MicrophoneSource{public:bool muted=false,defer_running=false,running=false;int starts=0,stops=0;std::function<void(const std::vector<uint8_t>&)> cb;Info get_audio_stream_info(){return {};}bool is_muted(){return muted;}bool is_running(){return running&&!defer_running;}void start(){starts++;running=true;}void stop(){stops++;running=false;}template<typename F>void add_data_callback(F f){cb=f;}};}
namespace ring_buffer{class RingBuffer{std::mutex m;std::vector<uint8_t>d;size_t cap;public:explicit RingBuffer(size_t n):cap(n){}static std::shared_ptr<RingBuffer>create(size_t n){return std::make_shared<RingBuffer>(n);}size_t available(){std::lock_guard<std::mutex>l(m);return d.size();}size_t free(){std::lock_guard<std::mutex>l(m);return cap-d.size();}void reset(){std::lock_guard<std::mutex>l(m);d.clear();}size_t write(void*p,size_t n){std::lock_guard<std::mutex>l(m);auto*b=(uint8_t*)p;d.insert(d.end(),b,b+n);return n;}size_t read(void*p,size_t n,int){std::lock_guard<std::mutex>l(m);n=std::min(n,d.size());memcpy(p,d.data(),n);d.erase(d.begin(),d.begin()+n);return n;}};}
}
struct srmodel_list_t{int num;char**model_name;};struct esp_afe_sr_data_t{bool vad_loaded=false;};
struct afe_config_t{bool aec_init,se_init,ns_init,vad_init,agc_init,wakenet_init;char*ns_model_name;char*vad_model_name;int afe_ns_mode;char*wakenet_model_name;char*wakenet_model_name_2;int wakenet_mode,memory_alloc_mode;float afe_linear_gain;bool fixed_first_channel,fixed_output_channel,output_playback_channel;int afe_ringbuf_size;bool debug_init;struct{int mic_num,ref_num,total_ch_num,sample_rate;}pcm_config;};
enum{AFE_NS_MODE_NET,AFE_TYPE_SR,AFE_MODE_LOW_COST,DET_MODE_90,DET_MODE_95,AFE_MEMORY_ALLOC_MORE_PSRAM,WAKENET_DETECTED};
struct afe_fetch_result_t{int ret_value,wakeup_state,wakenet_model_index,wake_word_index;int vad_state=0;float ringbuff_free_pct=1.0f;};
struct esp_afe_sr_iface_t{esp_afe_sr_data_t*(*create_from_config)(afe_config_t*);int(*add_wakenet_model)(esp_afe_sr_data_t*,const char*);int(*get_feed_chunksize)(esp_afe_sr_data_t*);int(*get_feed_channel_num)(esp_afe_sr_data_t*);int(*get_fetch_channel_num)(esp_afe_sr_data_t*);int(*get_samp_rate)(esp_afe_sr_data_t*);int(*get_fetch_chunksize)(esp_afe_sr_data_t*);int(*feed)(esp_afe_sr_data_t*,int16_t*);afe_fetch_result_t*(*fetch_with_delay)(esp_afe_sr_data_t*,int);void(*destroy)(esp_afe_sr_data_t*);int(*reset_wakenet_threshold)(esp_afe_sr_data_t*,int);int(*enable_ns)(esp_afe_sr_data_t*);int(*disable_ns)(esp_afe_sr_data_t*);int(*enable_vad)(esp_afe_sr_data_t*);int(*disable_vad)(esp_afe_sr_data_t*);int(*set_wakenet_threshold)(esp_afe_sr_data_t*,int,float);};
inline esp_afe_sr_data_t md;
inline esp_afe_sr_data_t*create_fake(afe_config_t*c){creates++;created_vad.push_back(c->vad_init);md.vad_loaded=c->vad_init;assert((c->vad_init&&c->vad_model_name&&!strcmp(c->vad_model_name,"vadnet1_medium"))||(!c->vad_init&&!c->vad_model_name));assert(c->wakenet_init&&!c->aec_init&&c->ns_init&&c->afe_ns_mode==AFE_NS_MODE_NET&&!strcmp(c->ns_model_name,"nsnet2")&&!c->agc_init&&!c->se_init);assert(!strcmp(c->wakenet_model_name,"wn10_alexa")&&!strcmp(c->wakenet_model_name_2,"wn10_de_halloesp"));return fail_create?nullptr:&md;}
inline int add_fake(esp_afe_sr_data_t*,const char*n){assert(false && "No third-model registration allowed");return -1;}
inline int samples_fake(esp_afe_sr_data_t*){return input_samples;}inline int channels_fake(esp_afe_sr_data_t*){return bad_format?2:1;}inline int rate_fake(esp_afe_sr_data_t*){return input_rate;}
inline int feed_fake(esp_afe_sr_data_t*,int16_t*){if(feed_result<=0)return feed_result.load();feed_count++;return 1;}
inline afe_fetch_result_t*fetch_fake(esp_afe_sr_data_t*,int){static afe_fetch_result_t r;fetch_invocations++;if(null_fetch)return nullptr;if(int e=injected_fetch_error.exchange(0)){r={e,0,0,0};return &r;}std::this_thread::sleep_for(std::chrono::milliseconds(1));if(fetch_count>=feed_count){r={ESP_FAIL,0,0,0};return &r;}fetch_count++;r={0,target_id>0?WAKENET_DETECTED:0,target_id.load(),1};return &r;}
inline void destroy_fake(esp_afe_sr_data_t*){destroys++;}
inline int reset_fake(esp_afe_sr_data_t*,int id){assert(id==1||id==2);return missing_model&&id==2?-1:1;}
inline esp_afe_sr_iface_t iface={create_fake,add_fake,samples_fake,channels_fake,channels_fake,rate_fake,samples_fake,feed_fake,fetch_fake,destroy_fake,reset_fake,[](esp_afe_sr_data_t*){ns_enables++;return ns_enable_result;},[](esp_afe_sr_data_t*){ns_disables++;return ns_disable_result;},[](esp_afe_sr_data_t*p){assert(p->vad_loaded);vad_enables++;return vad_enable_result;},[](esp_afe_sr_data_t*p){assert(p->vad_loaded);vad_disables++;return vad_disable_result;},[](esp_afe_sr_data_t*,int,float){return 1;}};
extern "C" inline srmodel_list_t*srmodel_load(const void*){loads++;static char a[]="wn10_alexa",b[]="wn10_de_halloesp",c[]="nsnet2",d[]="vadnet1_medium";static char*n[]={a,b,c,d};static srmodel_list_t l{4,n};return &l;}
extern "C" inline void esp_srmodel_deinit(srmodel_list_t*){frees++;}
extern "C" inline afe_config_t*afe_config_init(const char*f,srmodel_list_t*m,int,int){assert(!strcmp(f,"M")&&m->num==4);return new afe_config_t{};}
extern "C" inline afe_config_t*afe_config_check(afe_config_t*c){c->pcm_config={1,0,1,16000};return c;}
extern "C" inline void afe_config_free(afe_config_t*c){delete c;}
extern "C" inline const esp_afe_sr_iface_t*esp_afe_handle_from_config(afe_config_t*){return &iface;}
'''
(inc/'common.h').write_text(common)
for p in ["esphome/components/switch/switch.h","esphome/components/ota/ota_backend.h","esphome/core/component.h","esphome/core/automation.h","esphome/core/preferences.h","esphome/core/static_task.h","esphome/core/log.h","esphome/core/hal.h","esphome/components/microphone/microphone_source.h","esphome/components/ring_buffer/ring_buffer.h","freertos/FreeRTOS.h","freertos/semphr.h","esp_err.h","esp_heap_caps.h","esp_timer.h","esp_system.h","esp_afe_sr_models.h","model_path.h"]:
 q=inc/p;q.parent.mkdir(parents=True,exist_ok=True);q.write_text('#pragma once\n#include "common.h"\n')
pinned=inc/'esphome/components/onju_wakenet/pinned_task.h'
pinned.parent.mkdir(parents=True,exist_ok=True)
pinned.write_text('''#pragma once
#include "common.h"
namespace esphome::onju_wakenet { class PinnedTask:public StaticTask {public:bool create(void(*f)(void*),const char*n,int stack,void*p,int prio,bool psram,int core){assert(prio==3&&!psram);assert((!strcmp(n,"wn_afe_fetch")&&core==1&&stack==8192)||(!strcmp(n,"wn_afe_feed")&&core==0&&stack==4096));return StaticTask::create(f,n,stack,p,prio,psram);}};}
''')
code=r'''

#include "common.h"
#define protected public
#include "onju_wakenet.h"
#undef protected
#include "onju_wakenet.cpp"
#include <iostream>
using namespace esphome;using namespace esphome::onju_wakenet;
alignas(16) uint8_t blob[1024]{};
struct Rig{microphone::MicrophoneSource mic;bool allowed=true;WakeNet w;Rig(){feed_count=0;fetch_count=0;w.set_model_blob(blob,sizeof(blob));w.set_microphone_source(&mic);w.set_can_listen([&]{return allowed;});w.setup();w.set_ha_available(true);}void pump(bool audio=true){w.loop();if(audio&&w.is_detecting_wake_word()){std::vector<uint8_t>d(256,1);mic.cb(d);}std::this_thread::sleep_for(std::chrono::milliseconds(2));}void finish(){for(int i=0;i<1000&&w.is_running();i++)pump();assert(!w.is_running());}~Rig(){if(w.is_running()){w.stop();finish();}}};
int main(){
 stored.clear();
 // Threshold requests are applied by the existing worker, without recreate,
 // microphone restart or extra producer/consumer tasks.
 {Rig r;target_id=0;r.w.start();for(int i=0;i<30;i++)r.pump();int c=creates,starts=r.mic.starts;
  for(int value:{75,25,50}){r.w.set_sensitivity(value);for(int i=0;i<30;i++)r.pump();assert(r.w.sensitivity_applied_==value&&creates==c&&r.mic.starts==starts&&r.w.ready_&&!r.w.failed_);}
 }
 // A-F: same boot snapshot through desired-state changes and every AFE recreate.
 for(bool boot:{false,true})for(bool ns:{false,true}){
  stored.clear();stored[0x56414431]=boot;stored[0x4E534E32]=ns;
  {Rig r;VoiceActivityDetectionSwitch vs;NoiseSuppressionSwitch nswitch;vs.set_parent(&r.w);nswitch.set_parent(&r.w);target_id=0;
   r.w.loop();assert(vs.has_state&&vs.state==boot&&!r.w.is_vad_restart_required()&&!r.w.is_vad_load_confirmed());
   int ve=vad_enables,vd=vad_disables;r.w.start();for(int i=0;i<30;i++)r.pump();
   assert(created_vad.back()==boot&&r.w.vad_applied_==int(boot)&&vad_enables==ve+int(boot)&&vad_disables==vd&&nswitch.state==ns);
   int c=creates,starts=r.mic.starts,writes=saves;
   vs.control(!boot);for(int i=0;i<30;i++)r.pump();
   assert(vs.state==!boot&&r.w.vad_requested_==!boot&&r.w.is_vad_boot_loaded()==boot&&r.w.is_vad_restart_required());
   assert(creates==c&&r.mic.starts==starts&&r.w.vad_applied_==int(boot)&&vad_enables==ve+int(boot)&&vad_disables==vd&&saves==writes+1);
   // Identical desired state writes nothing; changing back clears restart_required.
   vs.control(!boot);r.w.loop();assert(saves==writes+1);
   vs.control(boot);r.w.loop();assert(!r.w.is_vad_restart_required()&&vs.state==boot&&saves==writes+2);
   vs.control(!boot);r.w.loop();assert(r.w.is_vad_restart_required());
   // NS remains runtime-switchable and does not affect either VAD state.
   nswitch.control(!ns);for(int i=0;i<30;i++)r.pump();assert(nswitch.state==!ns&&vs.state==!boot&&r.w.is_vad_boot_loaded()==boot);
   nswitch.control(ns);for(int i=0;i<30;i++)r.pump();assert(nswitch.state==ns&&r.w.is_vad_restart_required());
   // TTS/Assist and Mute/OFF use the existing stop/start lifecycle.
   for(int cycle=0;cycle<3;cycle++){
    r.w.stop();r.finish();if(cycle==1){r.mic.muted=true;r.w.start();assert(!r.w.is_running());r.mic.muted=false;}
    if(cycle==2){r.allowed=false;r.w.start();assert(!r.w.is_running());r.allowed=true;}
    r.w.start();for(int i=0;i<30;i++)r.pump();
    assert(created_vad.back()==boot&&r.w.is_vad_boot_loaded()==boot&&r.w.vad_applied_==int(boot)&&r.w.is_vad_restart_required()&&vs.state==!boot&&nswitch.state==ns);
   }
   assert(vad_enables==ve+4*int(boot)&&vad_disables==vd);
   // Leave the opposite desired state persisted; no reboot was performed in this Rig.
  }
  // A new Rig represents a real device boot and now adopts the saved wish.
  {Rig r;assert(r.w.vad_requested_==!boot&&!r.w.is_vad_load_confirmed());target_id=0;r.w.start();for(int i=0;i<30;i++)r.pump();assert(created_vad.back()==!boot&&r.w.is_vad_boot_loaded()==!boot&&r.w.is_vad_load_confirmed()&&!r.w.is_vad_restart_required()&&r.w.vad_applied_==int(!boot)&&r.w.ns_requested_==ns);}
 }
 stored.clear();{Rig r;assert(!r.w.vad_requested_&&!r.w.is_vad_boot_loaded()&&r.w.ns_requested_);}
 stored[0x56414431]=7;{Rig r;assert(!r.w.vad_requested_&&!r.w.is_vad_boot_loaded());}
 // A real native VAD enable error with boot-loaded ON remains fail-closed.
 stored[0x56414431]=1;{Rig r;vad_enable_result=-1;r.w.start();r.finish();assert(r.w.failed_&&r.mic.starts==0&&!r.w.is_vad_load_confirmed()&&!r.w.is_vad_boot_loaded());vad_enable_result=1;}
 for(bool loaded:{false,true})for(bool desired:{false,true}){Rig r;r.w.vad_loaded_=loaded;r.w.vad_load_confirmed_=true;r.w.vad_requested_=desired;assert(r.w.is_vad_restart_required()==(desired!=loaded));}
 {Rig r;fail_create=true;r.w.start();r.finish();assert(!r.w.is_vad_load_confirmed()&&!r.w.is_vad_boot_loaded());fail_create=false;}
 stored.clear();

 // Fixed last-failure storage must survive history exhaustion and subsequent attempts.
 {Rig r;target_id=0;for(int i=0;i<80;i++)r.w.diag("TEST_HISTORY_FULL");
  r.w.diag_context(0,0,false,true,true,false);r.w.diag_trigger("va_end");heap_free=50000;r.w.start();r.finish();
  assert(r.w.last_failure_.generation==1&&std::string(r.w.last_failure_.trigger.load())=="VA_RECOVERY");
  assert(std::string(r.w.last_failure_.error.load())=="AFE_ERR_MEMORY_PRE"&&r.w.last_failure_.free==50000&&r.w.last_failure_.recovery==1);
  const auto phase=std::string(r.w.last_failure_.phase.load());r.w.dump_config();r.w.diag("TEST_AFTER_FAILURE");assert(std::string(r.w.last_failure_.phase.load())==phase);
  heap_free=210000;r.w.diag_trigger("unmute");r.w.start();for(int i=0;i<25;i++)r.pump(false);
  assert(r.w.start_diag_.generation==2&&r.w.last_failure_.generation==1&&r.w.ready_&&!r.w.gen_fetch_);
  for(int i=0;i<30;i++)r.pump();assert(r.w.gen_pcm_&&r.w.gen_feed_&&r.w.gen_fetch_&&r.w.gen_operational_);
  assert(std::string(r.w.last_failure_.error.load())=="NONE"&&r.w.last_failure_.generation==0);
  assert(r.w.start_diag_.afe_generation==2&&r.w.start_diag_.feed_generation==2&&r.w.start_diag_.fetch_generation==2);
  r.w.stop();r.finish();assert(!r.w.start_diag_.handle&&!r.w.start_diag_.feed_task);
 }
 // NS is default ON, acknowledged only after native init; switching happens at feed boundaries.
 {Rig r;NoiseSuppressionSwitch sw;sw.set_parent(&r.w);assert(r.w.ns_requested_&&!sw.has_state);target_id=0;r.w.start();for(int i=0;i<30;i++)r.pump();assert(sw.has_state&&sw.state&&r.w.ns_applied_==1);
  int c=creates,starts=r.mic.starts,writes=saves;
  for(bool on:{false,true,false,true}){sw.control(on);for(int i=0;i<30;i++)r.pump();assert(sw.state==on&&r.w.ns_applied_==int(on)&&r.mic.is_running()&&!r.w.failed_);assert(creates==c&&r.mic.starts==starts);}
  assert(saves==writes+4);writes=saves;int calls=ns_enables+ns_disables;sw.control(true);for(int i=0;i<10;i++)r.pump();assert(saves==writes&&ns_enables+ns_disables==calls);
  ns_disable_result=-1;sw.control(false);for(int i=0;i<30;i++)r.pump();int failures=ns_disables;assert(sw.state&&r.w.ns_applied_==1&&!r.w.failed_);for(int i=0;i<30;i++)r.pump();assert(ns_disables==failures);ns_disable_result=0;int before_retry_writes=saves;sw.control(false);for(int i=0;i<30;i++)r.pump();assert(!sw.state&&saves==before_retry_writes);
  sw.control(true);for(int i=0;i<10;i++)r.pump();sw.control(false);for(int i=0;i<30;i++)r.pump();assert(!sw.state);r.w.stop();r.finish();}
 // Simulated preference reload: OFF then ON, including stopped/muted requests and recovery.
 for(bool on:{false,true}){
  {Rig r;assert(!r.w.ns_requested_);if(on)r.w.set_noise_suppression(true);}
  {Rig r;NoiseSuppressionSwitch sw;sw.set_parent(&r.w);assert(r.w.ns_requested_.load()==on);target_id=0;r.w.start();for(int i=0;i<30;i++)r.pump();assert(sw.has_state&&sw.state==on&&r.w.ns_applied_==int(on));
   r.mic.muted=true;r.w.loop();r.finish();int starts=r.mic.starts;r.w.set_noise_suppression(!on);r.w.start();assert(!r.w.is_running()&&r.mic.starts==starts);r.w.set_noise_suppression(on);r.mic.muted=false;
   r.allowed=false;r.w.start();assert(!r.w.is_running());r.allowed=true;r.w.start();for(int i=0;i<30;i++)r.pump();assert(r.w.is_detecting_wake_word()&&r.w.ns_applied_==int(on));r.w.stop();r.finish();
   // A VA/TTS pause uses the same stop/start lifecycle; mode survives each new AFE.
   r.w.start();for(int i=0;i<30;i++)r.pump();assert(r.w.ns_applied_==int(on)&&r.w.is_detecting_wake_word());r.w.stop();r.finish();}
 }
 stored.clear();
 // Native NS enable failure is fail-closed before microphone start.
 {Rig r;ns_enable_result=-1;r.w.start();r.finish();assert(r.w.failed_&&r.mic.starts==0&&r.w.get_received_audio_bytes()==0);ns_enable_result=1;}
 // Actual worker waits without fetch before audio, then runs after a real successful feed.
 {Rig r;target_id=0;r.mic.defer_running=true;int before=fetch_invocations;r.w.start();for(int i=0;i<30;i++)r.pump(false);assert(r.w.ready_&&!r.mic.is_running()&&!r.w.failed_);assert(fetch_invocations==before&&r.w.get_received_audio_bytes()==0&&feed_count==0);r.mic.defer_running=false;for(int i=0;i<20;i++)r.pump(false);assert(r.mic.is_running()&&fetch_invocations==before);for(int i=0;i<30;i++)r.pump();assert(fetch_invocations>before&&feed_count>0&&r.w.get_successful_inferences()>0);r.w.stop();r.finish();
  before=fetch_invocations;r.w.start();for(int i=0;i<30;i++)r.pump(false);assert(fetch_invocations==before);r.w.stop();r.finish();}
 // Unsuccessful feed must not open the gate; feeder failure must wake cleanup.
 {Rig r;target_id=0;feed_result=0;int before=fetch_invocations;r.w.start();for(int i=0;i<30;i++)r.pump();assert(r.w.get_received_audio_bytes()>0&&fetch_invocations==before&&!r.w.first_feed_done_);feed_result=1;for(int i=0;i<20;i++)r.pump();assert(fetch_invocations>before);r.w.stop();r.finish();}
 {Rig r;feed_result=-2;r.w.start();r.finish();assert(r.w.failed_);feed_result=1;}
 // Stop before the first feed must wake the blocked fetch worker and free resources.
 {Rig r;r.w.start();for(int i=0;i<20;i++)r.pump(false);r.w.stop();r.finish();assert(!r.w.failed_);}
 // Known native no-data status re-arms on new feed; unknown errors/null handle remain fatal.
 {Rig r;target_id=0;r.w.start();injected_fetch_error=ESP_FAIL;for(int i=0;i<30;i++)r.pump();assert(!r.w.failed_&&r.w.get_successful_inferences()>0);for(int i=0;i<40;i++)r.pump(false);int before=fetch_invocations;for(int i=0;i<20;i++)r.pump(false);assert(fetch_invocations==before);for(int i=0;i<20;i++)r.pump();assert(fetch_invocations>before);r.w.stop();r.finish();}
 for(int kind=0;kind<2;kind++){Rig r;target_id=0;r.w.start();if(kind==0)injected_fetch_error=-2;else null_fetch=true;r.finish();assert(r.w.failed_);null_fetch=false;}
 {Rig r;r.allowed=false;r.w.start();assert(!r.w.is_running());r.allowed=true;r.mic.muted=true;r.w.start();assert(!r.w.is_running());r.mic.muted=false;r.w.set_active_words({});r.w.start();assert(!r.w.is_running());}
 stored.clear();
 for(int id=1;id<=2;id++){Rig r;r.w.set_active_words({WakeNet::WORD_IDS[id-1]});int before=adds;target_id=id;r.w.start();r.finish();assert(adds==before);assert(r.w.detected_trigger_.calls==1&&r.w.get_successful_inferences()>0&&r.w.get_received_audio_bytes()>0);assert(r.mic.stops==1&&r.w.detected_trigger_.last==WakeNet::PHRASES[id-1]);}
 {Rig r;r.w.set_active_words({"alexa","hallo_esp"});int count=saves;r.w.set_active_words({"hallo_esp","alexa"});assert(saves==count);r.w.set_active_words({"alexa","hallo_esp","removed_word"});assert(r.w.active_mask_==3);r.w.set_active_words({"unknown"});assert(r.w.active_mask_==3);}
 {Rig r;assert(r.w.word_enabled(0)&&r.w.word_enabled(1)&&!r.w.word_enabled(2));}
 {Rig r;target_id=1;r.w.set_active_words({"hallo_esp"});r.w.start();for(int i=0;i<30;i++)r.pump();assert(r.w.detected_trigger_.calls==0&&r.w.get_successful_inferences()>0);r.w.stop();r.finish();}
 {Rig r;r.w.set_active_words({"alexa"});target_id=4;r.w.start();r.finish();assert(r.w.failed_&&r.w.detected_trigger_.calls==0);}
 for(int kind=0;kind<4;kind++){Rig r;target_id=1;if(kind==0)fail_create=true;if(kind==1)bad_format=true;if(kind==2)heap_free=50000;if(kind==3)missing_model=true;r.w.start();r.finish();assert(r.w.failed_&&r.w.detected_trigger_.calls==0);fail_create=false;add_result=3;bad_format=false;missing_model=false;heap_free=210000;}
 {Rig r;target_id=1;r.w.set_active_words({"alexa"});r.w.start();for(int i=0;i<1000&&!r.w.done_.load();i++)r.pump();assert(r.w.done_);r.w.stop();r.w.loop();assert(!r.w.is_running()&&r.w.detected_trigger_.calls==0);}
 {Rig r;target_id=0;r.w.start();for(int i=0;i<20;i++)r.pump();assert(r.w.is_detecting_wake_word());r.mic.muted=true;r.w.loop();r.finish();assert(!r.w.accepting_&&r.w.detected_trigger_.calls==0);}
 {Rig r;int enabled=0;r.w.set_on_enabled([&]{enabled++;});r.w.start();r.w.on_ota_global_state(ota::OTA_STARTED,0,0,nullptr);r.finish();r.w.start();assert(!r.w.is_running());r.w.on_ota_global_state(ota::OTA_ERROR,0,0,nullptr);assert(enabled==1);}
 {Rig r;target_id=0;r.w.start();for(int i=0;i<15;i++)r.pump();r.w.set_active_words({});r.finish();assert(r.w.detected_trigger_.calls==0);}
 stored.clear();stored[0x574E4131]=0;{Rig r;assert(!r.w.is_enabled());}
 stored.clear();stored[0x574E4131]=1;{Rig r;assert(r.w.word_enabled(0));}
 stored.clear();stored[0x574E4133]=5;{Rig r;assert(r.w.word_enabled(0)&&!r.w.word_enabled(1));}
 stored.clear();{Rig r;assert(r.w.word_enabled(0)&&r.w.word_enabled(1));}
 assert(loads==frees&&creates-destroys==2&&adds==0); // Two deliberately failed creates, including loaded-state test.
 std::cout<<"PASS: feed-before-fetch regression (delayed mic, no PCM, zero/failed feed, cancellation, restart, transient no-data, fatal/null fetch); actual AFE consumer lifecycle; two configured models, IDs 1/2, no dynamic registration, invalid/removed IDs rejected, PCM/feed/fetch, persistent mask migration, Mute/OFF, cancellation, low-memory failure, cleanup and OTA guard. Vendor AFE/DSP and FreeRTOS mocked; no target-runtime claim.\n";
}
'''
(out/'test.cpp').write_text(code)
src=str(ROOT/'onju-voice-assets/tetele-production/components/onju_wakenet')
subprocess.run(['g++','-std=c++17','-pthread','-fsanitize=address,undefined','-g','-Wno-unused-parameter','-I'+str(inc),'-I'+src,str(out/'test.cpp'),'-o',str(out/'test')],check=True)
r=subprocess.run([str(out/'test')],capture_output=True,text=True,timeout=30);print(r.stdout);assert r.returncode==0,r.stderr
(out/'result.json').write_text(json.dumps({'PASS':True,'vendor_DSP_mocked':True,'actual_component':True,'asan_ubsan':True},indent=2))
