from pathlib import Path
import subprocess,tempfile,re
s=Path('/config/onju-voice-assets/tetele-production/components/onju_wakenet/onju_wakenet.cpp').read_text()
h=Path('/config/onju-voice-assets/tetele-production/components/onju_wakenet/onju_wakenet.h').read_text()
fields=h[h.index('  struct DropDiagnostics {'):h.index('  // Per-generation counters')]
cb=s.split('source_->add_data_callback([this](const std::vector<uint8_t>&data){',1)[1].split('\n  });',1)[0]
ring=s.split('void WakeNet::diag_ring(uint32_t free_bytes){',1)[1].split('\n}\nvoid WakeNet::heap_capture_regions',1)[0]
feed=s[s.index('    if(result<0){self->drop_diag_'):s.index('    if(!self->gen_feed_.exchange')]
code=r'''
#include <atomic>
#include <vector>
#include <cstdint>
#include <cassert>
struct Source{bool muted=false;bool is_muted(){return muted;}};
struct Ring{unsigned free_n=16384,free_calls=0,writes=0,write_result=512;unsigned free(){free_calls++;return free_n;}unsigned write(uint8_t*,unsigned n){writes++;return write_result<n?write_result:n;}};
struct W {
FIELDS
struct {unsigned feed_zero=0,feed_success=0;} flow_diag_;
Source src;Source *source_=&src;Ring rb;Ring *ring_=&rb;
std::atomic<bool> accepting_{true},gen_pcm_{false},failed_{false},stop_requested_{false};
std::atomic<uint32_t> audio_bytes_{0},drops_{0};
void diag(const char*,intptr_t=0,bool=false){}
void diag_ring(uint32_t free_bytes){RING}
void pcm(const std::vector<uint8_t>&data){CALLBACK}
void feed(int result){auto *self=this;do{FEED}while(false);}
};
int main(){
W w;w.pcm(std::vector<uint8_t>(511));assert(w.drop_diag_.invalid==1&&w.drops_==1&&w.rb.free_calls==0&&w.rb.writes==0);
w.rb.free_n=511;w.pcm(std::vector<uint8_t>(512));assert(w.drop_diag_.full==1&&w.drops_==2&&w.rb.writes==0);assert(w.drop_diag_.ring_min_free==511&&w.drop_diag_.ring_max==15873);
w.rb.free_n=512;w.pcm(std::vector<uint8_t>(512));assert(w.drops_==2&&w.audio_bytes_==512&&w.rb.writes==1);
w.rb.write_result=128;w.pcm(std::vector<uint8_t>(512));assert(w.audio_bytes_==640&&w.drop_diag_.write_short==1&&w.drops_==2); // diagnostic only; original total unchanged
w.accepting_=false;w.pcm(std::vector<uint8_t>(17));assert(w.drop_diag_.pcm_calls==5&&w.drop_diag_.pcm_bytes==2064&&w.drop_diag_.eligible==4&&w.drops_==2);
w.feed(0);assert(w.drop_diag_.feed_zero==1&&w.drops_==3&&!w.failed_);
w.feed(-7);assert(w.drop_diag_.feed_negative==1&&w.failed_&&w.drops_==3);
W x;x.feed(1024);assert(x.drop_diag_.feed_zero==0&&x.drop_diag_.feed_negative==0&&x.drops_==0);
static_assert(sizeof(W::DropDiagnostics)<=64);
}
'''.replace('FIELDS',fields).replace('RING',ring).replace('CALLBACK',cb).replace('FEED',feed)
assert 'drop_diag_.short_read++;self->drops_++;continue;' in s
assert s.count('uxTaskGetStackHighWaterMark(nullptr)')==3
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'test.cpp').write_text(code)
 subprocess.run(['g++','-std=c++17','-fsanitize=address,undefined',str(p/'test.cpp'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
print('PASS actual callback/feed branches: invalid/full precedence, boundary/write results unchanged, aggregate independent, no duplicate ring query, ring sample, scalar <=64 B')
