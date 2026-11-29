"""Execute the real owner state machine with deterministic lifecycle endpoints."""
from pathlib import Path
import tempfile,subprocess,runpy
root=Path('/config');src=root/'onju-voice-assets/tetele-production/components'
with tempfile.TemporaryDirectory() as td:
 d=Path(td)
 common=r'''
#pragma once
#include <functional>
#include <cstdint>
#include <utility>
#include <cassert>
inline uint32_t clock_ms=0;inline uint32_t millis(){return clock_ms;}
#define ESP_LOGI(...)
#define ESP_LOGW(...)
#define ESP_LOGCONFIG(...)
namespace esphome {
class Component{public:bool enabled=false;virtual void setup(){};virtual void loop(){};virtual void dump_config(){};void enable_loop(){enabled=true;}void disable_loop(){enabled=false;}};
template<class...T>struct Trigger{int calls=0;void trigger(){calls++;}};
namespace onju_wakenet {class WakeNet{public:uint32_t gen=10;bool running=false,ready=false,pcm=false,feed=false,fetch=false;int producers=0,consumers=0,mismatch=0,starts=0,stops=0;uint32_t get_generation(){return gen;}bool is_running(){return running;}bool is_recovery_ready(uint32_t g){return gen==g&&running&&ready&&pcm&&feed&&fetch&&producers==1&&consumers==1&&mismatch==0;}bool stop_owned(uint32_t g,const char*){if(g!=gen)return false;++stops;running=ready=false;producers=consumers=0;return true;}void start(){++starts;++gen;running=true;ready=pcm=feed=fetch=false;producers=consumers=0;}void diag_trigger(const char*){};};}
namespace esp_adf {class ADFMicrophone{public:bool stopped=true;int stops=0;bool is_stopped(){return stopped;}void stop(){++stops;stopped=true;}};}
namespace voice_assistant {class VoiceAssistant{public:uint32_t run=1,source=10;bool running=false;int stops=0;uint32_t get_run_id(){return run;}uint32_t get_run_source_generation(){return source;}bool is_running(){return running;}void request_stop(){++stops;running=false;}};}
}
'''
 (d/'common.h').write_text(common)
 for p in ['esphome/core/component.h','esphome/core/automation.h','esphome/core/hal.h','esphome/core/log.h','esphome/components/onju_wakenet/onju_wakenet.h','esphome/components/adf_pipeline/microphone/esp_adf_microphone.h','esphome/components/voice_assistant/voice_assistant.h']:
  f=d/p;f.parent.mkdir(parents=True,exist_ok=True);f.write_text('#pragma once\n#include "common.h"\n')
 (d/'onju_recovery.h').write_text((src/'onju_recovery/onju_recovery.h').read_text())
 (d/'test.cpp').write_text(r'''
#include "common.h"
#define protected public
#include "onju_recovery.h"
#undef protected
using namespace esphome;using R=onju_recovery::Recovery;
struct Rig{onju_wakenet::WakeNet w;esp_adf::ADFMicrophone mic;voice_assistant::VoiceAssistant va;R r;bool allowed=true,idle=true,handover=true;Rig(){clock_ms=0;r.set_wakenet(&w);r.set_microphone(&mic);r.set_voice_assistant(&va);r.set_allowed([&]{return allowed;});r.set_media_idle([&]{return idle;});r.set_handover_idle([&]{return handover;});r.setup();}void tick(uint32_t dt=1){clock_ms+=dt;r.loop();}void healthy(){w.running=w.ready=w.pcm=w.feed=w.fetch=true;w.producers=w.consumers=1;mic.stopped=false;}};
int main(){
 // One end owns one async start. Create/ready alone never means PASS.
 {Rig x;assert(x.r.request(1,R::END));x.tick();assert(x.w.starts==1&&x.r.is_busy());x.w.ready=true;x.tick();assert(x.r.passes_==0);x.healthy();x.tick();assert(x.r.passes_==1&&!x.r.is_busy()&&x.r.success_.calls==1);}
 // ERROR then END, repeated ERROR and delayed END coalesce before and after create.
 {Rig x;assert(x.r.request(1,R::ERROR));assert(!x.r.request(1,R::ERROR));assert(!x.r.request(1,R::END));x.tick(999);assert(x.w.starts==0);x.tick(2);assert(x.w.starts==1);assert(!x.r.request(1,R::END));assert(!x.r.request(1,R::ERROR));assert(x.w.stops==0);x.healthy();x.tick();assert(x.r.passes_==1&&x.r.starts_==1);assert(!x.r.request(1,R::END));assert(x.w.stops==0);}
 // Reversed near-order, with error arriving before the start: once-only error-tone hold.
 {Rig x;x.r.request(1,R::END);assert(x.r.request(1,R::ERROR));x.tick(999);assert(x.w.starts==0);x.tick(2);x.healthy();x.tick();assert(x.w.starts==1&&x.r.passes_==1);}
 // Reversed order with an already-started target: no stop, no error-tone replay.
 {Rig x;x.r.request(1,R::END);x.tick();assert(!x.r.request(1,R::ERROR));assert(x.w.starts==1&&x.w.stops==0);x.healthy();x.tick();}
 // Late callback after success and even after a new VA run must not stop the new generation.
 {Rig x;x.r.request(1,R::END);x.tick();x.healthy();x.tick();x.va.run=2;x.va.running=true;assert(!x.r.request(1,R::ERROR));assert(!x.r.request(1,R::END));x.tick();assert(x.w.stops==0&&x.va.stops==1&&x.r.stale_==2);}
 // No PASS with missing PCM/feed/fetch, wrong worker counts or mismatched context.
 {Rig x;x.r.request(1,R::END);x.tick();x.healthy();x.w.fetch=false;x.tick();assert(x.r.passes_==0);x.w.fetch=true;x.w.consumers=2;x.tick();assert(x.r.passes_==0);x.w.consumers=1;x.w.mismatch=1;x.tick();assert(x.r.passes_==0);x.w.mismatch=0;x.tick();assert(x.r.passes_==1);}
 // A canceled/failed create yields a defined failure and no endless duplicate retry.
 {Rig x;x.r.request(1,R::END);x.tick();x.w.running=false;x.tick();assert(x.r.phase_==R::FAILED&&!x.r.enabled);assert(!x.r.request(1,R::ERROR));assert(x.w.starts==1);}
 // Timed-out owned target is stopped; an independently newer generation never is.
 {Rig x;x.r.request(1,R::END);x.tick();x.tick(15001);assert(x.r.phase_==R::FAILED&&x.w.stops==1&&!x.w.running);}
 {Rig x;x.r.request(1,R::END);x.tick();++x.w.gen;x.healthy();x.tick();assert(x.r.phase_==R::FAILED&&x.w.stops==0&&x.w.running);}
 // Even the FIRST late callback must not claim a newer independently-started AFE.
 {Rig x;x.w.gen=11;x.w.running=true;x.r.request(1,R::END);x.tick();assert(x.r.phase_==R::OBSERVING&&x.w.starts==0&&x.w.stops==0);x.healthy();x.tick();assert(x.r.passes_==1);}
 // Genuine active disconnect aborts VA once; subsequent END is a duplicate.
 {Rig x;x.va.running=true;x.r.request(1,R::DISCONNECT);assert(!x.va.running&&x.va.stops==1);x.r.request(1,R::END);x.tick();x.healthy();x.tick();assert(x.w.starts==1&&x.w.stops==0&&x.va.stops==1);}
 // Disconnect during an existing recovery cannot tear down its target.
 {Rig x;x.r.request(1,R::END);x.tick();x.r.request(1,R::DISCONNECT);assert(x.w.stops==0);x.healthy();x.tick();}
 // Playback and active VA barriers preserve normal/long TTS; handover must also finish.
 {Rig x;x.va.running=true;x.idle=false;x.r.request(1,R::END);x.tick(60000);assert(x.w.starts==0&&x.va.stops==0&&x.r.is_busy());x.va.running=false;x.tick();assert(x.w.starts==0);x.idle=true;x.handover=false;x.tick();assert(x.w.starts==0);x.handover=true;x.tick();assert(x.w.starts==1);}
 // Repeated consecutive sessions each own exactly one new generation.
 {Rig x;for(unsigned n=1;n<=4;n++){x.va.run=n;x.va.source=x.w.gen;x.w.running=false;x.mic.stopped=true;x.r.request(n,n%2?R::END:R::ERROR);x.r.request(n,R::END);x.tick(1001);x.healthy();x.tick();assert(x.r.passes_==n&&x.w.starts==int(n));}assert(x.w.stops==0);}
 // A second local request coalesces; an already healthy generation is retained.
 {Rig x;x.r.request_local("handover_failure");x.r.request_local("duplicate");x.tick();x.healthy();x.tick();x.r.request_local("timer_end");assert(x.w.starts==1&&x.w.stops==0);}
}
''')
 subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-fsanitize=address,undefined','-I'+str(d),str(d/'test.cpp'),'-o',str(d/'test')],check=True)
 subprocess.run([str(d/'test')],check=True)
print('PASS actual Recovery state machine: terminal permutations, duplicated/stale callbacks, target generation protection, startup fail/timeout, disconnect, long TTS, strict readiness, multiple runs')
# Actual source wiring: events are tagged at receipt, before deferred dispatch.
va=(src/'voice_assistant/voice_assistant.cpp').read_text()
assert 'this->defer([this, run=this->run_id_]() { this->emit_end_(run); });' in va
assert 'this->defer([this, code, message, run=this->run_id_]() { this->emit_error_(run,code,message); });' in va
assert va.count('this->end_trigger_.trigger();')==1 and va.count('this->error_trigger_.trigger(code,message);')==1
assert '++this->run_id_' in va and 'this->run_source_generation_=this->onju_wakenet_' in va
wn=(src/'onju_wakenet/onju_wakenet.cpp').read_text();assert 'self->ready_=false;self->diag("AFE_CLEANUP_COMPLETE");self->done_=true' in wn
h=(src/'onju_wakenet/onju_wakenet.h').read_text();assert 'if(get_generation()!=generation)return false;stop(reason)' in h
assert 'flow_diag_.feed_live.load()==1' in h and 'gen_pcm_.load()' in h and 'flow_diag_.fetch_success.load()>0' in h
y=(root/'onju-voice.yaml').read_text();assert 'get_callback_run_id(), onju_recovery::Recovery::END' in y and 'get_callback_run_id(), onju_recovery::Recovery::ERROR' in y
block=y[y.index('  - id: onju_wakeword_recover'):y.index('  - id: reset_led',y.index('  - id: onju_wakeword_recover'))]
assert 'request_local' in block and 'onju_wakenet.stop' not in block and 'onju_wakenet.start' not in block
assert y.count('healthy local listening retained')==2
print('PASS real VA deferred token capture, guarded stop, readiness, cleanup flag and YAML ownership wiring')
# Integration: the real WakeNet implementation, real owner, mocked native DSP only.
f=runpy.run_path(str(root/'tools/test_wakenet_lifecycle.py'));inc=f['inc']
for rel,body in {
 'esphome/components/onju_wakenet/onju_wakenet.h':'#include \"'+str(src/'onju_wakenet/onju_wakenet.h')+'\"',
 'esphome/components/voice_assistant/voice_assistant.h':'namespace esphome::voice_assistant {class VoiceAssistant{public:uint32_t run=1,source=10;bool running=false;uint32_t get_run_id(){return run;}uint32_t get_run_source_generation(){return source;}bool is_running(){return running;}void request_stop(){running=false;}};}',
 'esphome/components/adf_pipeline/microphone/esp_adf_microphone.h':'namespace esphome::esp_adf {class ADFMicrophone{public:microphone::MicrophoneSource*p;bool is_stopped(){return !p->running;}void stop(){p->stop();}};}'
}.items():
 p=inc/rel;p.parent.mkdir(parents=True,exist_ok=True);p.write_text('#pragma once\n#include "common.h"\n'+body)
prefix=f['code'].split('int main(){')[0]
code=prefix+'\n#include "'+str(src/'onju_recovery/onju_recovery.h')+'"\n'+r'''
int main(){Rig r;target_id=0;r.w.start_diag_.generation=10;r.mic.defer_running=true;
esp_adf::ADFMicrophone m;m.p=&r.mic;voice_assistant::VoiceAssistant va;onju_recovery::Recovery owner;
owner.set_wakenet(&r.w);owner.set_microphone(&m);owner.set_voice_assistant(&va);owner.set_allowed([&]{return r.allowed;});owner.set_media_idle([]{return true;});owner.set_handover_idle([]{return true;});owner.setup();
owner.request(1,onju_recovery::Recovery::END);owner.loop();
for(int i=0;i<50&&!r.w.ready_;i++)r.pump(false);
assert(r.w.get_generation()==11&&r.w.ready_&&!r.mic.is_running());
assert(r.w.flow_diag_.feed_calls==0&&r.w.afe_alive_);
int d=destroys,c=creates;assert(!owner.request(1,onju_recovery::Recovery::ERROR));assert(!owner.request(1,onju_recovery::Recovery::END));owner.loop();
assert(destroys==d&&r.w.afe_alive_&&r.w.get_generation()==11);
r.mic.defer_running=false;for(int i=0;i<60;i++){r.pump();owner.loop();}
assert(r.w.is_recovery_ready(11)&&!owner.is_busy()&&creates==c&&destroys==d);
assert(!r.w.stop_owned(10,"stale-test")&&r.w.is_recovery_ready(11));
va.run=2;assert(!owner.request(1,onju_recovery::Recovery::ERROR));assert(r.w.is_recovery_ready(11));
r.w.stop();r.finish();assert(!r.w.ready_&&!r.w.is_recovery_ready(11));
std::cout<<"PASS real WakeNet+owner: generation11 startup survives delayed END/ERROR before first PCM; becomes genuinely healthy; stale generation cannot stop it; cleanup clears ready\n";
}
'''
p=f['out']/'recovery_owner_integration.cpp';p.write_text(code);exe=p.with_suffix('');subprocess.run(['g++','-std=c++17','-pthread','-fsanitize=address,undefined','-g','-I'+str(inc),'-I'+f['src'],str(p),'-o',str(exe)],check=True);subprocess.run([str(exe)],check=True)
# Compile the actual VA run allocation and dispatch helpers, then execute old
# deferred callbacks after another run has begun. No reimplementation of tagging.
with tempfile.TemporaryDirectory() as td:
 p=Path(td);part=va[va.index('void VoiceAssistant::emit_end_'):va.index('void VoiceAssistant::request_stop()')]
 end='this->defer([this, run=this->run_id_]() { this->emit_end_(run); });'
 err='this->defer([this, code, message, run=this->run_id_]() { this->emit_error_(run,code,message); });'
 fixture=r'''
#include <cassert>
#include <functional>
#include <string>
#include <vector>
#include <cstdint>
#define USE_ONJU_WAKENET
#define ESP_LOGI(...)
#define ESP_LOGD(...)
#define ESP_LOGE(...)
enum class State{IDLE,START_MICROPHONE,START_PIPELINE};
struct Mic{bool muted=false;bool is_muted(){return muted;}};
struct Wake{uint32_t gen=10;uint32_t get_generation(){return gen;}};
struct VoiceAssistant{uint32_t run_id_=0,callback_run_id_=0,run_source_generation_=0;bool continuous_=false,silence_detection_=false;State state_=State::IDLE;Mic mic,*mic_source_=&mic;Wake wn,*onju_wakenet_=&wn;void*api_client_=this;
struct Trigger{VoiceAssistant*v;void trigger(){v->observed.push_back(v->callback_run_id_);}void trigger(const std::string&,const std::string&){v->observed.push_back(v->callback_run_id_);}};
Trigger end_trigger_{this},error_trigger_{this};std::vector<uint32_t>observed;std::vector<std::function<void()>>pending;
void set_state_(State a,State){state_=a;}void defer(std::function<void()>f){pending.push_back(f);}void emit_end_(uint32_t);void emit_error_(uint32_t,const std::string&,const std::string&);void request_start(bool,bool);
'''
 fixture+='void queue_end(){'+end+'}\nvoid queue_error(){std::string code="stt-no-text-recognized",message="No text";'+err+'}\n};\n'
 tests=r'''
int main(){VoiceAssistant v;v.request_start(false,true);assert(v.run_id_==1&&v.run_source_generation_==10);v.request_start(false,true);assert(v.run_id_==1);v.queue_error();v.queue_end();v.state_=State::IDLE;v.wn.gen=11;v.request_start(false,true);assert(v.run_id_==2&&v.run_source_generation_==11);for(auto&f:v.pending)f();assert(v.observed.size()==2&&v.observed[0]==1&&v.observed[1]==1);}
'''
 (p/'test.cpp').write_text(fixture+part+tests);subprocess.run(['g++','-std=c++17',str(p/'test.cpp'),'-o',str(p/'test')],check=True);subprocess.run([str(p/'test')],check=True)
print('PASS actual VA methods: accepted starts allocate one run/source generation; deferred ERROR/END keep old run after next accepted start')
