#pragma once
#include "esphome/core/component.h"
#include "esphome/core/automation.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include "esphome/components/onju_wakenet/onju_wakenet.h"
#include "esphome/components/adf_pipeline/microphone/esp_adf_microphone.h"
#include "esphome/components/voice_assistant/voice_assistant.h"
namespace esphome::onju_recovery {
// All methods run on the ESPHome mainloop. Native AFE ownership stays in WakeNet.
class Recovery : public Component {
 public:
  enum Event : uint8_t { END, ERROR, DISCONNECT, LOCAL };
  enum Phase : uint8_t { IDLE, FINISHING, DRAINING, OBSERVING, PASSED, FAILED };
  void set_wakenet(onju_wakenet::WakeNet *p){wn_=p;}
  void set_microphone(esp_adf::ADFMicrophone *p){mic_=p;}
  void set_voice_assistant(voice_assistant::VoiceAssistant *p){va_=p;}
  void set_allowed(std::function<bool()> fn){allowed_=std::move(fn);}
  void set_media_idle(std::function<bool()> fn){media_idle_=std::move(fn);}
  void set_handover_idle(std::function<bool()> fn){handover_idle_=std::move(fn);}
  void setup() override {disable_loop();}
  Trigger<> *get_success_trigger(){return &success_;}
  bool is_busy() const {return phase_==FINISHING||phase_==DRAINING||phase_==OBSERVING;}
  bool request(uint32_t run,Event event){
    ++requests_;if(event==ERROR)++errors_;if(event==END)++ends_;
    ESP_LOGI("onju.recovery","REQUEST run=%u current=%u event=%u phase=%u gen=%u",unsigned(run),unsigned(va_->get_run_id()),unsigned(event),unsigned(phase_),unsigned(wn_->get_generation()));
    if(run!=va_->get_run_id()){++stale_;return false;}
    if(is_busy()){
      if(run==run_){
        // A late error may extend only the pre-start finish barrier, never stop the target.
        if(event==ERROR&&phase_==FINISHING&&!error_seen_){error_seen_=true;error_at_=millis();return true;}
        if(event==DISCONNECT&&phase_==FINISHING)stop_va_();
        ++duplicates_;return false;
      }
      fail_("run_superseded",false);
    }
    if(phase_!=IDLE && run==run_){++duplicates_;return false;}
    begin_(run,event);return true;
  }
  void request_local(const char *reason){
    ESP_LOGI("onju.recovery","LOCAL reason=%s gen=%u phase=%u",reason,unsigned(wn_->get_generation()),unsigned(phase_));
    if(is_busy()||va_->is_running()||wn_->is_recovery_ready(wn_->get_generation()))return;
    begin_(va_->get_run_id(),LOCAL);
  }
  void loop() override {
    if(!is_busy())return;
    if(va_->get_run_id()!=run_){fail_("run_superseded",false);return;}
    const uint32_t now=millis();
    if(!allowed_()){fail_("listening_disabled",true);return;}
    if(phase_==FINISHING){
      if(error_seen_&&uint32_t(now-began_)>45000){fail_("finish_timeout",false);return;}
      if(error_seen_&&uint32_t(now-error_at_)<1000)return; // Existing error-tone hold, once/run.
      if(va_->is_running()||!media_idle_()||!handover_idle_())return;
      if(wn_->is_recovery_ready(wn_->get_generation())){target_=wn_->get_generation();pass_();return;}
      if(wn_->get_generation()!=source_){
        // A separate valid startup has moved ownership. Observe it, never destroy it.
        target_=wn_->get_generation();owned_target_=false;phase_=OBSERVING;since_=now;return;
      }
      stop_va_();
      if(wn_->is_running())wn_->stop_owned(source_,"recovery_source");
      phase_=DRAINING;since_=now;
    }
    if(phase_==DRAINING){
      if(wn_->get_generation()!=source_){fail_("source_generation_changed",false);return;}
      if(uint32_t(now-since_)>10000){fail_("release_timeout",false);return;}
      if(wn_->is_running())return;
      if(!mic_->is_stopped()){if(!mic_stop_sent_){mic_stop_sent_=true;mic_->stop();}return;}
      if(va_->is_running()||!media_idle_()||!handover_idle_())return;
      wn_->diag_trigger(error_seen_?"va_error":"va_end");wn_->start();
      target_=wn_->get_generation();owned_target_=true;++starts_;
      ESP_LOGI("onju.recovery","START run=%u source=%u target=%u",unsigned(run_),unsigned(source_),unsigned(target_));
      phase_=OBSERVING;since_=now;return;
    }
    if(phase_==OBSERVING){
      if(wn_->get_generation()!=target_){fail_("target_generation_changed",false);return;}
      if(wn_->is_recovery_ready(target_)){pass_();return;}
      if(!wn_->is_running()){fail_("startup_aborted",false);return;}
      if(uint32_t(now-since_)>15000)fail_("startup_timeout",true);
    }
  }
  void dump_config() override {
    ESP_LOGCONFIG("onju.recovery","run=%u phase=%u source=%u target=%u requests=%u errors=%u ends=%u duplicates=%u stale=%u starts=%u pass=%u fail=%u",
      unsigned(run_),unsigned(phase_),unsigned(source_),unsigned(target_),unsigned(requests_),unsigned(errors_),unsigned(ends_),unsigned(duplicates_),unsigned(stale_),unsigned(starts_),unsigned(passes_),unsigned(failures_));
  }
 protected:
  void begin_(uint32_t run,Event event){
    run_=run;source_=event==LOCAL?wn_->get_generation():va_->get_run_source_generation();target_=0;owned_target_=false;mic_stop_sent_=false;va_stop_sent_=false;
    error_seen_=event==ERROR;began_=since_=error_at_=millis();phase_=FINISHING;enable_loop();
    ESP_LOGI("onju.recovery","OWNER run=%u event=%u source=%u",unsigned(run_),unsigned(event),unsigned(source_));
    if(event==DISCONNECT)stop_va_();
  }
  void stop_va_(){if(!va_stop_sent_&&va_->get_run_id()==run_){va_stop_sent_=true;va_->request_stop();}}
  void pass_(){++passes_;phase_=PASSED;disable_loop();ESP_LOGI("onju.recovery","PASS run=%u target=%u starts=%u; microphone+PCM+feed+fetch confirmed",unsigned(run_),unsigned(target_),unsigned(starts_));success_.trigger();}
  void fail_(const char *why,bool stop_target){
    ++failures_;if(stop_target&&owned_target_&&va_->get_run_id()==run_)wn_->stop_owned(target_,"recovery_abort");
    phase_=FAILED;disable_loop();ESP_LOGW("onju.recovery","FAIL run=%u target=%u reason=%s",unsigned(run_),unsigned(target_),why);
  }
  onju_wakenet::WakeNet *wn_{nullptr};esp_adf::ADFMicrophone *mic_{nullptr};voice_assistant::VoiceAssistant *va_{nullptr};
  std::function<bool()> allowed_,media_idle_,handover_idle_;
  Trigger<> success_;
  Phase phase_{IDLE};bool error_seen_{false},owned_target_{false},mic_stop_sent_{false},va_stop_sent_{false};
  uint32_t run_{0},source_{0},target_{0},began_{0},since_{0},error_at_{0};
  uint32_t requests_{0},errors_{0},ends_{0},duplicates_{0},stale_{0},starts_{0},passes_{0},failures_{0};
};
}
