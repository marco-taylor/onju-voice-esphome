from pathlib import Path
import subprocess,tempfile,json
r=Path('/config');src=r/'onju-voice-assets/tetele-production/components/onju_wakenet'
with tempfile.TemporaryDirectory() as td:
 d=Path(td)
 def write(p,s):
  f=d/p;f.parent.mkdir(parents=True,exist_ok=True);f.write_text(s)
 write('sensitivity.h',(src/'sensitivity.h').read_text());write('sensitivity_number.h',(src/'sensitivity_number.h').read_text())
 write('onju_wakenet.h','''#pragma once
#include "sensitivity.h"
namespace esphome {namespace setup_priority {constexpr float DATA=600;} class Component{public:virtual void setup(){};virtual float get_setup_priority()const{return 0;}};namespace onju_wakenet {class WakeNet{int v=50;public:void set_sensitivity(int n){v=n;}int get_sensitivity()const{return v;}};}}
''')
 write('esphome/components/number/number.h','''#pragma once
namespace esphome {inline bool present=false;inline float stored=0;inline int saves=0;class ESPPreferenceObject {public:bool load(float *p){*p=stored;return present;}bool save(const float*p){stored=*p;present=true;saves++;return true;}};inline unsigned preference_key=0;class Preferences{public:template<typename T>ESPPreferenceObject make_preference(unsigned key){preference_key=key;return {};}};inline Preferences preferences;inline Preferences *global_preferences=&preferences;namespace number {class Number{public:float state=0;void publish_state(float v){state=v;}template<typename T>ESPPreferenceObject make_entity_preference(){return {};}protected:virtual void control(float)=0;};}}
''')
 write('test.cpp','''#include <cassert>
#include <limits>
#include <initializer_list>
#define protected public
#include "sensitivity_number.h"
#undef protected
using namespace esphome;using namespace esphome::onju_wakenet;
struct Native {mutable int reset=0,set=0;mutable float slots[2]{};int reset_wakenet_threshold(int*,int)const{reset++;return 1;}int set_wakenet_threshold(int*,int i,float v)const{set++;slots[i-1]=v;return 1;}};
int main(){Native n;int data=0;assert(apply_sensitivity(&n,&data,50)&&n.reset==2&&n.set==0);
float prior[2]={1,1};for(int v=0;v<=100;v++){assert(valid_sensitivity(v));for(int slot=1;slot<=2;slot++){float f=sensitivity_threshold(v,slot);assert(f>=0.4f&&f<=0.9999f&&f<prior[slot-1]);prior[slot-1]=f;}}
assert(std::abs(sensitivity_threshold(50,1)-0.6f)<1e-6f);assert(std::abs(sensitivity_threshold(50,2)-0.5909f)<1e-6f);
assert(apply_sensitivity(&n,&data,75)&&n.set==2);assert(std::abs(n.slots[0]-0.55f)<1e-6f&&std::abs(n.slots[1]-0.5409f)<1e-6f);
WakeNet p;SensitivityNumber number;number.set_parent(&p);number.setup();assert(p.get_sensitivity()==50&&number.state==50&&saves==0&&preference_key==0x574E5331);
number.control(75);assert(p.get_sensitivity()==75&&number.state==75&&stored==75&&saves==1);
number.control(75);assert(saves==1);for(float v:{-1.f,101.f,0.5f,std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()})number.control(v);assert(saves==1&&stored==75&&number.state==75);
WakeNet p2;SensitivityNumber restored;restored.set_parent(&p2);restored.setup();assert(p2.get_sensitivity()==75&&restored.state==75&&saves==1);
stored=101;SensitivityNumber invalid;invalid.set_parent(&p2);invalid.setup();assert(p2.get_sensitivity()==50);
}
''')
 subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-I'+str(d),str(d/'test.cpp'),'-o',str(d/'test')],check=True);subprocess.run([str(d/'test')],check=True)
source=(src/'onju_wakenet.cpp').read_text();worker=source[source.index('void WakeNet::worker'):]
assert worker.index('apply_sensitivity(iface,data,sensitivity_wanted,self->mode_boot_==0)')<worker.index('auto*result=iface->fetch_with_delay')
assert 'set_wakenet_threshold' not in source[:source.index('void WakeNet::worker')]
assert 'entity_category=ENTITY_CATEGORY_CONFIG' in (src/'number.py').read_text()
meta=json.loads((src.parents[1]/'sdk/esp-sr-wakenet/wakenet-model.json').read_text());blob=(src.parents[1]/'sdk/esp-sr-wakenet/wakenet-two.bin').read_bytes()
for model,expected in [('wn10_alexa',b'alexa_3_0.6_0.609'),('wn10_de_halloesp',b'halloespde_3_0.5909_0.6058')]:
 f=next(x for x in meta['files'] if x['model']==model and x['name']=='_MODEL_INFO_');assert expected in blob[f['offset']:f['offset']+f['size']]
print('PASS mapping monotonic/range/per-model defaults; exact native reset at50; both native slots; persistence/default/invalid inputs; serialized owner; config category; pinned model defaults')
