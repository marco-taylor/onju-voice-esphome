from pathlib import Path
import tempfile,subprocess
source=Path('/config/onju-voice-assets/tetele-production/components/onju_wakenet/peak_trace.cpp').read_text()
source=source.replace('namespace esphome::onju_wakenet::peak_trace {', 'namespace esphome::onju_wakenet::peak_trace { void dump();', 1)
source='\n'.join(x for x in source.splitlines() if not x.startswith('#include'))
preamble=r'''
#include <cstdint>
#include <cstddef>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <atomic>
#include <limits>
#include <cassert>
#define USE_ONJU_PEAK_TRACE
#define IRAM_ATTR
#define MALLOC_CAP_INTERNAL 1
#define MALLOC_CAP_DMA 2
#define MALLOC_CAP_SPIRAM 4
#define MALLOC_CAP_8BIT 8
#define ESP_LOGI(...) ((void)0)
int heap_caps_register_failed_alloc_callback(void(*)(size_t,uint32_t,const char*)){return 0;}
using TaskHandle_t=void*; static void *task=(void*)1;static bool isr=false;
bool esp_ptr_internal(void*){return false;}
bool xPortInIsrContext(){return isr;} TaskHandle_t xTaskGetCurrentTaskHandle(){return task;}
uint32_t millis(){static uint32_t x=0;return x+=100;}
size_t heap_caps_get_free_size(unsigned caps){return caps&4?8000000:190000;}
size_t heap_caps_get_largest_free_block(unsigned){return 147456;}
struct esp_backtrace_frame_t{uint32_t pc=0,sp=0,next_pc=0;};
void esp_backtrace_get_start(uint32_t *pc,uint32_t*,uint32_t*){*pc=0x42001234;}
bool esp_backtrace_get_next_frame(esp_backtrace_frame_t*){return false;}
void *heap_caps_calloc(size_t a,size_t b,unsigned){return std::calloc(a,b);}
extern "C" void esp_heap_trace_alloc_hook(void*,size_t,uint32_t);

extern "C" void *__real_heap_caps_malloc_base(size_t n,uint32_t c){if(n==777||n==31)return nullptr;void *p=std::malloc(n);if(p)esp_heap_trace_alloc_hook(p,n,c);return p;}
extern "C" void *__real_heap_caps_calloc_base(size_t n,size_t s,uint32_t c){void *p=std::calloc(n,s);if(p)esp_heap_trace_alloc_hook(p,n*s,c);return p;}
extern "C" void *__real_heap_caps_aligned_alloc_base(size_t,size_t n,uint32_t c){return __real_heap_caps_malloc_base(n,c);}
extern "C" void *__real_heap_caps_realloc_base(void *old,size_t n,uint32_t c){void *p=std::realloc(old,n);if(p)esp_heap_trace_alloc_hook(p,n,c);return p;}
extern "C" void __real_heap_caps_free(void *p){std::free(p);}
'''
driver=r'''
int main(){using namespace esphome::onju_wakenet::peak_trace;
 static_assert(sizeof(Data)==188);setup();
 void *outside=__wrap_heap_caps_malloc_base(900,1);assert(data.requests==0);std::free(outside);
 begin(1);assert(status==1);category(3);
 void *a=__wrap_heap_caps_aligned_alloc_base(16,24576,1|8);
 void *b=__wrap_heap_caps_calloc_base(2,8192,4|8);
 void *d=__wrap_heap_caps_malloc_base(1024,1|2|8);
 assert(data.internal.size==24576&&data.internal.success&&data.internal.largest_before==147456&&data.internal.category==3);
 assert(data.successful.size==24576&&data.dma.size==1024&&data.psram.size==16384);
 assert(__wrap_heap_caps_malloc_base(31,1)==nullptr);assert(data.failed.size==31);
 assert(__wrap_heap_caps_malloc_base(777,1)==nullptr);assert(data.failed.size==777&&!data.failed.success);
 auto count=data.requests;task=(void*)2;void *other=__wrap_heap_caps_malloc_base(1800,1);assert(data.requests==count);std::free(other);task=(void*)1;
 isr=true;other=__wrap_heap_caps_malloc_base(1800,1);assert(data.requests==count);std::free(other);isr=false;
 assert(data.unwrapped==0);operational();assert(!active());finish(true);assert(status==2);assert(data.after.internal==190000);
 destroy_snapshot(false);std::free(a);std::free(b);std::free(d);destroy_snapshot(true);assert(destroy_done==1);
 begin(2);assert(data.generation==2&&data.requests==0&&!operational_seen&&destroy_done==0);category(3);a=__wrap_heap_caps_malloc_base(4096,1);assert(data.internal.size==4096);std::free(a);operational();finish(true);assert(status==2);begin(3);assert(data.generation==2);
 // Isolated second fixture: abort retains failure and blocks subsequent measurement.
 data={};status=0;destroy_done=0;operational_seen=false;begin(3);assert(__wrap_heap_caps_malloc_base(777,1)==nullptr);finish(false);assert(status==3&&data.failed.size==777);
 printf("PASS peak engine: inactive/task/ISR/window filters, all-size failure, independent caps, pre-request snapshot, success maxima, abort retention, generation freeze; Data=%zu\n",sizeof(Data));
}
'''
with tempfile.TemporaryDirectory() as tmp:
 p=Path(tmp);(p/'test.cpp').write_text(preamble+source+driver)
 subprocess.run(['g++','-std=c++17','-g','-fsanitize=address,undefined','-fno-omit-frame-pointer',str(p/'test.cpp'),'-o',str(p/'test')],check=True)
 subprocess.run([str(p/'test')],check=True)
