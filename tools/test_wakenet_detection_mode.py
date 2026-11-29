from pathlib import Path
import subprocess,tempfile
r=Path('/config');d=r/'onju-voice-assets/tetele-production/components/onju_wakenet'
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'test.cpp').write_text('''#include <cassert>
#include <cmath>
#include "detection_mode.h"
#include "sensitivity.h"
using namespace esphome::onju_wakenet;
struct Native{mutable int resets=0,sets=0;mutable float thresholds[2]{};int reset_wakenet_threshold(int*,int i)const{resets++;thresholds[i-1]=sensitivity_threshold(50,i);return 1;}int set_wakenet_threshold(int*,int i,float x)const{sets++;thresholds[i-1]=x;return 1;}};
int main(){assert(restored_detection_mode(0)==0);assert(restored_detection_mode(1)==1);for(int bad:{-1,2,255})assert(restored_detection_mode(bad)==0);assert(!detection_mode_restart_required(0,-1));assert(!detection_mode_restart_required(0,0));assert(detection_mode_restart_required(1,0));assert(detection_mode_restart_required(0,1));assert(!detection_mode_restart_required(1,1));int data=0;for(int v=0;v<=100;v++){Native a,b;assert(apply_sensitivity(&a,&data,v,true));assert(apply_sensitivity(&b,&data,v,false));assert(a.thresholds[0]==b.thresholds[0]&&a.thresholds[1]==b.thresholds[1]);assert(b.sets==2);if(v==50)assert(a.resets==2);}}
'''.replace('#include <cmath>','#include <cmath>\n#include <initializer_list>'))
 subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-I'+str(d),str(p/'test.cpp'),'-o',str(p/'test')],check=True);subprocess.run([str(p/'test')],check=True)
s=(d/'onju_wakenet.cpp').read_text();assert 'mode_boot_=restored_detection_mode(mode_requested_.load())' in s
assert 'cfg->wakenet_mode=self->mode_boot_==0?DET_MODE_90:DET_MODE_95' in s
assert s.index('AFE_ERR_MEMORY_POST')<s.index('self->mode_loaded_=self->mode_boot_')
select=(d/'detection_mode_select.h').read_text();assert '0x574E4D31' in select and 'preference_.save(&mode)' in select and 'restored_detection_mode(restored)' in select
assert 'sensitivity' not in select and 'request_start' not in select
assert 'entity_category=ENTITY_CATEGORY_CONFIG' in (d/'select.py').read_text()
print('PASS mode mapping/default/invalid restore, loaded confirmation, restart mismatch, persistence wiring, sensitivity thresholds identical for all101 values, no restart side effect')

# Compile and exercise the actual Select, including byte preference persistence.
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'esphome/components/select').mkdir(parents=True)
 (p/'detection_mode.h').write_text((d/'detection_mode.h').read_text())
 (p/'detection_mode_select.h').write_text((d/'detection_mode_select.h').read_text())
 (p/'onju_wakenet.h').write_text('''#pragma once
#include <cstdint>
#include <string>
#include "detection_mode.h"
namespace esphome {namespace setup_priority {constexpr float DATA=600;}class Component{public:virtual void setup(){};virtual float get_setup_priority()const{return 0;}};inline uint8_t stored=0;inline bool present=false;inline int saves=0;class ESPPreferenceObject{public:bool load(uint8_t*p){if(present)*p=stored;return present;}bool save(const uint8_t*p){stored=*p;present=true;saves++;return true;}};inline unsigned key=0;class Preferences{public:template<class T>ESPPreferenceObject make_preference(unsigned k){key=k;return {};}};inline Preferences preferences;inline Preferences*global_preferences=&preferences;namespace onju_wakenet {class WakeNet{int mode=0;public:void set_detection_mode(int x){mode=x;}int get_detection_mode()const{return mode;}};}}
''')
 (p/'esphome/components/select/select.h').write_text('''#pragma once
namespace esphome::select {class Select{public:std::string state;void publish_state(const std::string&s){state=s;}protected:virtual void control(const std::string&)=0;};}
''')
 (p/'test.cpp').write_text('''#include <cassert>
#define protected public
#include "detection_mode_select.h"
#undef protected
using namespace esphome;using namespace esphome::onju_wakenet;
int main(){WakeNet w;DetectionModeSelect s;s.set_parent(&w);s.setup();assert(w.get_detection_mode()==0&&s.state=="Normal"&&saves==0&&key==0x574E4D31);s.control("Aggressiv");assert(w.get_detection_mode()==1&&stored==1&&saves==1);s.control("Aggressiv");s.control("invalid");assert(saves==1&&stored==1);WakeNet w2;DetectionModeSelect restored;restored.set_parent(&w2);restored.setup();assert(w2.get_detection_mode()==1&&restored.state=="Aggressiv");s.control("Normal");assert(stored==0&&w.get_detection_mode()==0);stored=255;restored.setup();assert(w2.get_detection_mode()==0&&restored.state=="Normal");}
''')
 subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-I'+str(p),str(p/'test.cpp'),'-o',str(p/'test')],check=True);subprocess.run([str(p/'test')],check=True)
print('PASS actual Select default/control/invalid input/preference save/restore/invalid stored fallback')
