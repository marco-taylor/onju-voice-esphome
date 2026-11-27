from pathlib import Path
import subprocess,tempfile
root=Path('/config');inc=root/'onju-voice-assets/tetele-production/components/onju_wakenet'
code=r'''
#include "early_flow.h"
#include <cassert>
#include <iostream>
using esphome::onju_wakenet::EarlyFlow;
int main(){EarlyFlow e;e.reset(1);assert(sizeof(e)<1024);e.fetch_enter(100);e.fetch_exit(150,50,true,1000);assert(e.buckets[0].fetch_ok==0);e.start(1000,1,1,42);
e.feed_enter(1000);e.feed_exit(1001,1024,1,1,1000);e.fetch_enter(1002);e.fetch_exit(2000,998,true,937);
assert(e.buckets[0].feed_calls==1&&e.buckets[0].feed_ok==1&&e.buckets[0].fetch_ok==1);assert(e.buckets[0].gap_us==1850);assert(e.buckets[0].sum_us==998);assert(e.outside_max==852);
e.feed_enter(201000);e.feed_exit(201001,0,32,25,500);e.fetch_enter(201002);e.fetch_exit(202000,998,true,500);assert(e.zero_us==200001&&e.zero_feed==32&&e.zero_fetch==25&&e.zero_ring==500);assert(e.decline_us==201000);assert((e.buckets[1].ring&65535U)==500);
e.feed_exit(201010,0,33,25,500);assert(e.zero_feed==32);e.feed_exit(4999999+1000,1024,99,98,500);assert(e.buckets[24].feed_ok==1);e.feed_enter(5001000);assert(!e.active);assert(e.buckets[24].feed_calls==0);
e.reset(2);assert(e.zero_us==UINT32_MAX&&e.first_enter==0&&e.buckets[1].feed_zero==0&&e.generation==2&&!e.active);e.start(UINT32_MAX-99,0,0,0);e.feed_enter(100);assert(e.buckets[0].feed_calls==1);e.fetch_exit(150,10,false,-1);assert(e.buckets[0].fetch_ok==0&&e.buckets[0].ring==1000);std::cout<<"PASS early-flow state_bytes="<<sizeof(e)<<" boundary/wrap/generation/reset/latch/gap/ring tests\n";}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d);(p/'t.cpp').write_text(code);subprocess.run(['g++','-std=c++17','-fsanitize=address,undefined','-I'+str(inc),str(p/'t.cpp'),'-o',str(p/'t')],check=True);subprocess.run([str(p/'t')],check=True)
s=(inc/'onju_wakenet.cpp').read_text();h=(inc/'early_flow.h').read_text()
assert 'early_flow_.start(' in s and 'early_flow_.feed_enter(' in s and 'early_flow_.fetch_exit(' in s
assert not any(x in h for x in ('heap_caps','malloc(', 'new ', 'ESP_LOG', 'vTaskDelay'))
for n in ('131072','24576','4194304','98304','24576','2097152'):assert '<'+n in s
