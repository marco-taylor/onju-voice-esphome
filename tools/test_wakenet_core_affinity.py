from pathlib import Path
import re
r=Path('/config')
c=r/'onju-voice-assets/tetele-production/components/onju_wakenet'
s=(c/'onju_wakenet.cpp').read_text()
assert s.count('task_.create(worker,"wn_afe_fetch",8192,this,3,false,1)')==1
assert s.count('feed_task_.create(feeder,"wn_afe_feed",4096,self,3,false,0)')==1
p=(c/'pinned_task.h').read_text()
base=(r/'.esphome/wakenet10-afe-wifi-psram-build/onju-voice/src/esphome/core/static_task.cpp').read_text()
base=base[base.index('bool StaticTask::create('):base.index('\nbool StaticTask::destroy()')]
actual=p[p.index('bool create('):p.index('\n};')]
actual=actual.replace('bool create(', 'bool StaticTask::create(').replace('bool use_psram, BaseType_t core)', 'bool use_psram)')
actual=actual.replace('xTaskCreateStaticPinnedToCore(fn, name, this->stack_size_, param, priority, this->stack_buffer_.get(), this->tcb_.get(), core)', 'xTaskCreateStatic(fn, name, this->stack_size_, param, priority, this->stack_buffer_.get(), this->tcb_.get())')
normalize=lambda t:re.sub(r'\s+','',re.sub(r'//[^\n]*','',t))
assert normalize(actual)==normalize(base), 'Allocation/lifetime changed beyond affinity'
assert 'class PinnedTask final : public StaticTask' in p
assert 'bool destroy(' not in p and 'bool deallocate(' not in p
assert 'static_assert(sizeof(' in p
print('PASS exact affinity Feed0 Fetch1, priority3/3; identical StaticTask allocation and inherited join/delete; no extra state')
