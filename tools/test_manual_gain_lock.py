from pathlib import Path
import tempfile,subprocess
r=Path('/config');src=r/'onju-voice-assets/tetele-production/components/onju_gain'
with tempfile.TemporaryDirectory() as td:
 d=Path(td)
 def write(p,s):
  f=d/p;f.parent.mkdir(parents=True,exist_ok=True);f.write_text(s)
 write('esphome/core/component.h','#pragma once\nnamespace esphome{namespace setup_priority{constexpr float HARDWARE=800;}class Component{public:virtual void setup(){};virtual float get_setup_priority()const{return 0;}};}')
 write('esphome/core/preferences.h','''#pragma once
namespace esphome{inline bool stored_present=true;inline float stored=4;inline unsigned writes=0;class ESPPreferenceObject{public:bool load(float*p){if(stored_present)*p=stored;return stored_present;}bool save(const float*p){stored=*p;stored_present=true;writes++;return true;}};}
''')
 write('esphome/components/number/number.h','''#pragma once
#include "esphome/core/preferences.h"
namespace esphome::number{class Number{public:float state=0;void publish_state(float v){state=v;}template<class T>ESPPreferenceObject make_entity_preference(){static_assert(sizeof(T)==sizeof(float));return {};}protected:virtual void control(float)=0;};}
''')
 write('esphome/components/adf_pipeline/microphone/esp_adf_microphone.h','''#pragma once
#include <cstdint>
namespace esphome::esp_adf{class ADFMicrophone{public:bool agc=false;int applied=0;unsigned calls=0;bool is_auto_gain_active()const{return agc;}void set_gain_log2(uint8_t v){applied=v;calls++;}};}
''')
 write('esphome/core/log.h','#pragma once\n#define ESP_LOGW(...) ((void)0)\n')
 test='''#include <cassert>
#include <cmath>
#include <iostream>
#define protected public
#include "manual_gain_number.h"
#undef protected
using namespace esphome;using onju_gain::ManualGainNumber;
int main(){
 esp_adf::ADFMicrophone mic;ManualGainNumber n;n.set_microphone(&mic);n.setup();assert(n.state==4&&mic.applied==4&&n.is_editable()&&writes==0);
 n.control(3);assert(n.state==3&&mic.applied==3&&stored==3&&writes==1);
 n.control(4);assert(n.state==4&&mic.applied==4&&stored==4&&writes==2);
 mic.agc=true;assert(!n.is_editable());auto calls=mic.calls,oldwrites=writes;
 for(float v:{0.0f,1.0f,2.0f,3.0f,4.0f,5.0f,8.0f,NAN,INFINITY,-1.0f,2.5f}){n.control(v);n.request_manual_gain(v);assert(n.state==4&&n.manual_value_==4&&stored==4&&writes==oldwrites&&mic.calls==calls&&mic.applied==4&&mic.agc);}
 // Restoring while Auto Gain is already ON must restore the manual cache,
 // without switching off native AGC or writing a new preference.
 ManualGainNumber restored;restored.set_microphone(&mic);restored.setup();assert(restored.state==4&&stored==4&&mic.agc&&writes==oldwrites);
 mic.agc=false;assert(n.is_editable()&&mic.applied==4&&n.state==4);n.control(5);assert(mic.applied==5&&stored==5&&writes==oldwrites+1);
 for(float v:{NAN,INFINITY,-1.0f,6.0f,2.5f})n.control(v);assert(n.state==5&&stored==5&&writes==oldwrites+1);
 stored_present=false;ManualGainNumber defaults;defaults.set_microphone(&mic);defaults.setup();assert(defaults.state==3&&mic.applied==3);
 stored_present=true;stored=NAN;ManualGainNumber corrupt;corrupt.set_microphone(&mic);corrupt.setup();assert(corrupt.state==3&&mic.applied==3);
 std::cout<<"PASS OFF edits/apply/persistence, ON rejection before apply/save, stable state, unchanged AGC, ON->OFF manual restore, boot restore while ON, invalid values\n";
}
'''
 # Keep the escape in the generated C++ string literal.
 test=test.replace('values\n";','values\\n";')
 write('test.cpp',test)
 subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-I'+str(d),'-I'+str(src),str(d/'test.cpp'),str(src/'manual_gain_number.cpp'),'-o',str(d/'test')],check=True)
 subprocess.run([str(d/'test')],check=True)
y=(r/'onju-voice.yaml').read_text();assert 'platform: onju_gain\n    id: microphone_gain_setting\n    name: "Mikrofon-Gain"' in y
assert 'make_entity_preference<float>()' in (src/'manual_gain_number.cpp').read_text()
print('PASS same Number entity name and float preference contract; no generic TemplateNumber modification')
