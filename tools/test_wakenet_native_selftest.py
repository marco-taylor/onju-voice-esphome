from pathlib import Path
import subprocess,tempfile,hashlib,wave
r=Path(__file__).resolve().parents[1];c=r/'onju-voice-assets/tetele-production/components';d=c/'onju_native_selftest'
b=(d/'alexa.wav').read_bytes()
assert hashlib.sha256(b).hexdigest()=='c3e11ccc3a479471a8248a208ef9f99a2ba0f185076d99f7fa4d25ce379e6033'
with wave.open(str(d/'alexa.wav')) as w:assert (w.getframerate(),w.getsampwidth(),w.getnchannels(),w.getnframes())==(16000,2,1,32160)
cpp=r'''
#include "replay.h"
#include "guard.h"
#include <array>
#include <cassert>
using namespace esphome::onju_native_selftest;
int main(){
 assert(audio_blocked());exclusive_boot.store(false);assert(!audio_blocked());exclusive_boot.store(true);
 std::array<uint8_t,64320> pcm;for(size_t i=0;i<pcm.size();i++)pcm[i]=(i*7+3)&255;
 const auto original=pcm;alignas(16) int16_t out[512];
 for(size_t f=0;f<127;f++){
  assert(frame(pcm.data(),pcm.size(),f,out));auto *bytes=reinterpret_cast<uint8_t*>(out);
  for(size_t n=0;n<1024;n++){
   size_t offset=(f>=32?(f-32)*1024:0)+n;
   auto expected=(f>=32&&f<95&&offset<pcm.size())?pcm[offset]:0;
   assert(bytes[n]==expected);
  }
 }
 assert(!frame(pcm.data(),64319,0,out));assert(!frame(pcm.data(),64320,127,out));
 for(int cycle=0;cycle<5;cycle++){
  Cycle result;int calls=0;
  assert(replay(pcm.data(),pcm.size(),out,[&](int16_t*,size_t f){calls++;return f==65?1:0;},result));
  assert(calls==127&&result.first==65&&result.hits==1&&result.last==0);
 }
 Cycle no;int calls=0;assert(replay(pcm.data(),64320,out,[&](int16_t*,size_t){calls++;return 0;},no));assert(calls==127&&no.hits==0&&no.first==-1);
 Cycle error;calls=0;assert(!replay(pcm.data(),64320,out,[&](int16_t*,size_t f){calls++;return f==4?-1:0;},error));assert(calls==5);
 Cycle wrong;assert(!replay(pcm.data(),64320,out,[](int16_t*,size_t){return 2;},wrong));
 assert(pcm==original);
}
'''
with tempfile.TemporaryDirectory() as td:
 p=Path(td);(p/'test.cpp').write_text(cpp)
 subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-I'+str(d),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
# Diagnostic-only admission gates: removing only these additions reproduces base byte-for-byte.
inc='#ifdef USE_ONJU_NATIVE_SELFTEST\n#include "esphome/components/onju_native_selftest/guard.h"\n#endif\n'
gate='\n#ifdef USE_ONJU_NATIVE_SELFTEST\n    if (esphome::onju_native_selftest::audio_blocked()) return;\n#endif'
base_hashes={"onju_wakenet/onju_wakenet.cpp":"17cf3f669852a720190ad6877517d1fc331997a9c7a64ddac718d15af965668a","onju_startup/onju_startup.h":"ce12258952cf4dc8ae91d5823e008be7b73284cd5bffae01e5cdb39470789b96","voice_assistant/voice_assistant.cpp":"c51e9e6b12246a5678f12e650328031ada60dfd83994d8b8625d4abc946617b4","adf_pipeline/adf_pipeline.cpp":"60e61bae2bb59da504235293742f5e8026053f3fe0de7660a698f0bcb7e1ef05","adf_pipeline/microphone/esp_adf_microphone.cpp":"4c8ce130fb4779b4a5aaa75ce58c2868b8f0e46c9a38dce6155f27961997e32f"}
for rel,n in [('onju_wakenet/onju_wakenet.cpp',1),('onju_startup/onju_startup.h',1),('voice_assistant/voice_assistant.cpp',1),('adf_pipeline/adf_pipeline.cpp',2),('adf_pipeline/microphone/esp_adf_microphone.cpp',1)]:
 path=c/rel;s=path.read_text();assert s.count(inc)==1 and s.count(gate)==n
 assert hashlib.sha256(s.replace(inc,'').replace(gate,'').encode()).hexdigest()==base_hashes[rel],rel
s=(d/'onju_native_selftest.cpp').read_text()
assert 'saved_!=0 || attempted_ || task_.is_created()' in s
assert s.index('global_preferences->sync()')<s.index('task_.create(')
assert s.index('cycle("CONTROL",true)')<s.index('names[]={"A1"')<s.index('create("BEFORE_B_CREATE"')
a=s[s.index('if(ok){ok=cycle("CONTROL",true)'):s.index('if(ok)ok=create("BEFORE_B_CREATE"')]
assert 'clean(' not in a and a.count('destroy();')==1
assert a.index('destroy();')>a.index('memory("AFTER_TEST_A")')
assert 'BEFORE_A_CREATE' not in s
assert '0x574E5432' in s and '0x574E5431' not in s
assert 'MemoryRow memory_rows_[12]' in (d/'onju_native_selftest.h').read_text()
assert 'CycleRow cycle_rows_[11]' in (d/'onju_native_selftest.h').read_text()
assert s.count('wn->clean(model)')==1 and 'if(i)' in s
assert 'ESP.restart' not in s and 'esp_restart(' not in s and 'esp_afe_handle' not in s
assert 'return setup_priority::HARDWARE' in (d/'onju_native_selftest.h').read_text()
assert 'exclusive_boot.store(saved_!=2)' in s and 'current boot remains HOLD' in s
print('PASS: exact PCM framing/padding, full-cycle replay, error stop, default HOLD, production-byte preservation, one-shot/control/A/B wiring. Native model execution is NOT simulated as evidence.')
