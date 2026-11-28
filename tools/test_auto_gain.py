from pathlib import Path
import subprocess,tempfile,textwrap
r=Path('/config');p=r/'onju-voice-assets/tetele-production/components/adf_pipeline/microphone'
c=(p/'esp_adf_microphone.cpp').read_text();old=(r/'tools/fixtures/manual_gain_ba4c1dd.cpp').read_text()
def method(s,start,end):return s[s.index(start):s.index(end,s.index(start))]
read=method(c,'size_t ADFMicrophone::read(', '\nvoid ADFMicrophone::on_pipeline_state_change')
ref=method(old,'size_t ADFMicrophone::read(', '\nvoid ADFMicrophone::on_pipeline_state_change').replace('ADFMicrophone::','Reference::')
setter=method(c,'bool ADFMicrophone::set_auto_gain(', '\nvoid ADFMicrophone::measure_levels_')
process=method(c,'void ADFMicrophone::process_auto_gain_(', '\nvoid ADFMicrophone::setup')
with tempfile.TemporaryDirectory() as d:
 d=Path(d)
 (d/'esp_agc.h').write_text('''#pragma once
#include <cstdint>
enum agc_mode_t{AGC_MODE_2=2};inline bool oom=false;inline int opened=0,closed=0,calls=0;inline bool fail=false;
extern "C" inline int WebRtcAgc_Create(void**h){if(oom){*h=nullptr;return -1;}opened++;*h=reinterpret_cast<void*>(1);return 0;}
extern "C" inline int WebRtcAgc_Init(void*h,int32_t lo,int32_t hi,int16_t m,uint32_t rate){assert(h&&lo==0&&hi==255&&m==2&&rate==16000);return 0;}
inline void set_agc_config(void*,int g,int l,int t){assert(g==9&&l==1&&t==3);}
inline void esp_agc_close(void*){closed++;}
inline int esp_agc_process(void*,short*i,short*o,int n,int rate){assert(n==160&&rate==16000);calls++;if(fail)return -1;for(int k=0;k<n;k++)o[k]=std::clamp(int(i[k])*2,-32768,32767);return 0;}
''')
 harness=r'''#include <algorithm>
#include <cassert>
#include <vector>
#include <cstring>
#include <climits>
#include <iostream>
#define ESP_LOGE(...) ((void)0)
#define ESP_LOGI(...) ((void)0)
template<class T>T clamp(T x,T a,T b){return std::clamp(x,a,b);}
#include "native_auto_gain.h"
using esphome::esp_adf::NativeAutoGain;
struct PCM{int bits=32;std::vector<uint8_t>data;int get_bits_per_sample(){return bits;}size_t stream_read_bytes(char*p,size_t n){n=std::min(n,data.size());memcpy(p,data.data(),n);data.erase(data.begin(),data.begin()+n);return n;}};
struct Reference{PCM pcm_stream_;int64_t dc_prev_input_=0,dc_prev_output_=0;uint8_t gain_log2_=3;size_t read(int16_t*,size_t);};
struct ADFMicrophone:Reference{NativeAutoGain auto_gain_;bool set_auto_gain(bool);void process_auto_gain_(int16_t*,size_t);void measure_levels_(const int16_t*,size_t,bool){};size_t read(int16_t*,size_t);};
'''+ref+setter+process+read+r'''
int main(){
 // OFF: compare actual old/new conversion, DC state and clipping bit-for-bit.
 for(int bits:{16,24,32})for(int gain=0;gain<=5;gain++){
 ADFMicrophone a;Reference b;a.gain_log2_=b.gain_log2_=gain;a.pcm_stream_.bits=b.pcm_stream_.bits=bits;
 for(int i=0;i<1024;i++){uint32_t v=uint32_t(i)*2654435761U;int bytes=bits==16?2:4;for(int j=0;j<bytes;j++){a.pcm_stream_.data.push_back(v>>(j*8));b.pcm_stream_.data.push_back(v>>(j*8));}}
 while(!a.pcm_stream_.data.empty()){alignas(int32_t)int16_t x[512]{},y[512]{};size_t nx=a.read(x,512),ny=b.read(y,512);assert(nx==ny&&!memcmp(x,y,nx));assert(a.dc_prev_input_==b.dc_prev_input_&&a.dc_prev_output_==b.dc_prev_output_);}
 assert(!a.auto_gain_.active());}
 assert(opened==0);
 {ADFMicrophone a;a.pcm_stream_.bits=16;a.gain_log2_=4;assert(a.set_auto_gain(true));assert(a.set_auto_gain(true)&&opened==1);std::vector<int16_t> input(640,100);a.pcm_stream_.data.resize(input.size()*2);memcpy(a.pcm_stream_.data.data(),input.data(),input.size()*2);alignas(int32_t)int16_t x[512]{};std::vector<int16_t> out;while(!a.pcm_stream_.data.empty()){auto n=a.read(x,512);out.insert(out.end(),x,x+n/2);}assert(a.gain_log2_==4&&calls==4);for(int i=0;i<640;i++)assert(out[i]==(i<160?0:200));assert(a.set_auto_gain(false)&&!a.auto_gain_.active()&&closed==1);a.pcm_stream_.data={100,0};assert(a.read(x,2)==2&&x[0]==1600&&a.gain_log2_==4);}
 {ADFMicrophone a;a.gain_log2_=5;oom=true;assert(!a.set_auto_gain(true)&&!a.auto_gain_.active()&&a.gain_log2_==5);oom=false;}
 {ADFMicrophone a;assert(a.set_auto_gain(true));fail=true;int16_t x[160]{};a.process_auto_gain_(x,160);assert(!a.auto_gain_.active());fail=false;}
 assert(opened==closed);std::cout<<"PASS native adapter frame contract, default OFF zero native allocations, OFF bit-equivalence, ON/manual preservation, OFF restoration, OOM/process failure, no leaked native handles\n";
}
'''
 (d/'test.cpp').write_text(harness)
 subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-I'+str(d),'-I'+str(p),str(d/'test.cpp'),'-o',str(d/'test')],check=True)
 subprocess.run([str(d/'test')],check=True)
y=(r/'onju-voice.yaml').read_text()
assert 'restore_mode: RESTORE_DEFAULT_OFF' in y and 'id: auto_gain' in y
assert 'VAD Neustart erforderlich' in y and 'if (!id(wakenet).is_vad_load_confirmed()) return {};' in y
assert 'Effective Gain' not in y
print('PASS HA default OFF, actual-state publication, loaded-unknown availability, no fictitious effective gain')
