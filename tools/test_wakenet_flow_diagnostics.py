from pathlib import Path
import subprocess,tempfile
root=Path('/config');p=root/'onju-voice-assets/tetele-production/components/onju_wakenet'
s=(p/'onju_wakenet.cpp').read_text();h=(p/'onju_wakenet.h').read_text()
fields=h.split('  struct FlowDiagnostics {',1)[1].split('  } flow_diag_;',1)[0]
helpers=s[s.index('void WakeNet::flow_reset()'):s.index('void WakeNet::dump_config()')].replace('WakeNet::','W::')
code='''#include <atomic>
#include <cstdint>
#include <cassert>
#define ESP_FAIL -1
unsigned millis(){return 123;}
struct W{struct FlowDiagnostics{FIELDS}flow_diag_;struct{std::atomic<unsigned>generation{1};}start_diag_;void flow_reset();void flow_fetch(bool,int,float,unsigned);};
HELPERS
int main(){W w;w.flow_diag_.feed_live=1;w.flow_diag_.feed_peak=2;w.flow_reset();assert(w.flow_diag_.generation==1&&w.flow_diag_.since_ms==123);w.flow_fetch(true,0,1.0f,100);w.flow_fetch(true,0,0.25f,33000);w.flow_fetch(true,-1,0.5f,500);w.flow_fetch(false,-1,-1.0f,10);assert(w.flow_diag_.fetch_success==2&&w.flow_diag_.fetch_no_data==1&&w.flow_diag_.ring_first==1000&&w.flow_diag_.ring_last==500&&w.flow_diag_.ring_min==250&&w.flow_diag_.ring_max==1000&&w.flow_diag_.ring_samples==3);assert(w.flow_diag_.fetch_max_us==33000&&w.flow_diag_.fetch_long==1&&w.flow_diag_.fetch_sum_us==33610);w.start_diag_.generation=2;w.flow_reset();assert(w.flow_diag_.fetch_success==0&&w.flow_diag_.ring_first==UINT32_MAX&&w.flow_diag_.generation==2);assert(w.flow_diag_.feed_live==1&&w.flow_diag_.feed_peak==2);static_assert(sizeof(W::FlowDiagnostics)==84);}
'''.replace('FIELDS',fields).replace('HELPERS',helpers)
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'t.cpp').write_text(code);subprocess.run(['g++','-std=c++17','-fsanitize=address,undefined',str(p/'t.cpp'),'-o',str(p/'t')],check=True);subprocess.run([str(p/'t')],check=True)
assert 'cfg->afe_ringbuf_size=16' in s
for n in ('131072','24576','4194304','98304','24576','2097152'):assert '<'+n in s
assert 'new ' not in helpers and 'heap_caps' not in helpers
print('PASS flow counters: native percent scaling, no-data/null handling, per-generation reset, persistent overlap counters, 84-byte scalar state, guards unchanged')
