// Peak-only diagnostics. No dynamic storage, event history, free wrapper or stack unwinding.
#include "peak_trace.h"
#ifdef USE_ONJU_PEAK_TRACE
#include "esp_heap_caps.h"
#include "esp_attr.h"
#include "esp_memory_utils.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esphome/core/log.h"
#include <atomic>
#include <cstdint>
#include <cstddef>
namespace esphome::onju_wakenet::peak_trace {
struct Peak {uint32_t size,caps,caller,largest_before,success,category;};
struct Memory {uint32_t internal,largest,psram;};
struct Data {Peak internal,successful,dma,psram,failed;Memory before,after,destroy_before,destroy_after;uint32_t generation,requests,hooks,unwrapped,public_failures;};
static Data data{};
struct Context {uint32_t caller,largest,category;};
static Context context{};
static std::atomic<TaskHandle_t> owner{nullptr};
static std::atomic<uint32_t> status{0}; // 0 unused, 1 recording, 2 complete, 3 aborted
static std::atomic<uint32_t> destroy_done{0};
static uint32_t current_category=0;
static bool inside=false;
static std::atomic<bool> operational_seen{false};
static const char *const TAG="onju.peak";
static_assert(sizeof(Data)<=192,"peak payload budget");
static bool IRAM_ATTR active(){return status.load(std::memory_order_relaxed)==1&&!operational_seen.load(std::memory_order_relaxed)&&!xPortInIsrContext()&&xTaskGetCurrentTaskHandle()==owner.load(std::memory_order_relaxed);}
static Memory memory(){return {uint32_t(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),uint32_t(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),uint32_t(heap_caps_get_free_size(MALLOC_CAP_SPIRAM))};}
static void update(Peak &x,uint32_t n,uint32_t caps,bool ok){if(n>x.size)x={n,caps,inside?context.caller:0,inside?context.largest:0,uint32_t(ok),inside?context.category:current_category};}
static void observe(void *p,size_t n,uint32_t caps){bool internal=(caps&MALLOC_CAP_INTERNAL)||(p&&esp_ptr_internal(p));if(internal){update(data.internal,n,caps,p!=nullptr);if(p)update(data.successful,n,caps,true);}if(caps&MALLOC_CAP_DMA)update(data.dma,n,caps,p!=nullptr);if(caps&MALLOC_CAP_SPIRAM)update(data.psram,n,caps,p!=nullptr);if(!p&&n)update(data.failed,n,caps,false);}
static void allocation_failed(size_t n,uint32_t caps,const char*){if(active()){data.public_failures++;if(!inside)update(data.failed,n,caps,false);}}
void operational(){operational_seen.store(true,std::memory_order_release);}
void setup(){heap_caps_register_failed_alloc_callback(allocation_failed);}
void begin(uint32_t g){if(status.load()!=0){if(g!=2||status.load()!=2||!destroy_done.load())return;dump();data={};context={};destroy_done=0;operational_seen=false;inside=false;}owner=xTaskGetCurrentTaskHandle();data.generation=g;data.before=memory();current_category=1;status.store(1,std::memory_order_release);ESP_LOGI(TAG,"AFE_CREATE_TRACE_BEGIN gen=%u state_bytes=%u",unsigned(g),unsigned(sizeof(Data)+sizeof(Context)+sizeof(owner)+sizeof(status)+sizeof(destroy_done)+sizeof(current_category)+sizeof(inside)+sizeof(operational_seen)));}
void category(uint32_t c){if(active())current_category=c;}
void finish(bool ok){if(status.load()!=1||xTaskGetCurrentTaskHandle()!=owner.load())return;data.after=memory();status.store(ok?2:3,std::memory_order_release);ESP_LOGI(TAG,"AFE_CREATE_TRACE_%s gen=%u requests=%u hooks=%u uncovered=%u",ok?"END_OPERATIONAL":"ABORT",unsigned(data.generation),unsigned(data.requests),unsigned(data.hooks),unsigned(data.unwrapped));}
void destroy_snapshot(bool after){if(status.load()<2||destroy_done.load()||xTaskGetCurrentTaskHandle()!=owner.load())return;if(after){data.destroy_after=memory();destroy_done.store(1,std::memory_order_release);}else data.destroy_before=memory();}
static void log_peak(const char *kind,const Peak &p){ESP_LOGI(TAG,"PEAK kind=%s n=%u caps=0x%x pc=0x%x before=%u ok=%u category=%u",kind,unsigned(p.size),unsigned(p.caps),unsigned(p.caller),unsigned(p.largest_before),unsigned(p.success),unsigned(p.category));}
void dump(){uint32_t s=status.load(std::memory_order_acquire);ESP_LOGI(TAG,"PEAK_STATE status=%u destroy=%u",unsigned(s),unsigned(destroy_done.load(std::memory_order_acquire)));if(s<2)return;ESP_LOGI(TAG,"PEAK_META gen=%u requests=%u hooks=%u uncovered=%u public_fail=%u before=%u/%u/%u after=%u/%u/%u",unsigned(data.generation),unsigned(data.requests),unsigned(data.hooks),unsigned(data.unwrapped),unsigned(data.public_failures),unsigned(data.before.internal),unsigned(data.before.largest),unsigned(data.before.psram),unsigned(data.after.internal),unsigned(data.after.largest),unsigned(data.after.psram));log_peak("INTERNAL",data.internal);log_peak("INTERNAL_OK",data.successful);log_peak("DMA",data.dma);log_peak("PSRAM",data.psram);log_peak("FAILED",data.failed);if(destroy_done.load(std::memory_order_acquire))ESP_LOGI(TAG,"PEAK_DESTROY before=%u/%u/%u after=%u/%u/%u",unsigned(data.destroy_before.internal),unsigned(data.destroy_before.largest),unsigned(data.destroy_before.psram),unsigned(data.destroy_after.internal),unsigned(data.destroy_after.largest),unsigned(data.destroy_after.psram));}
}
extern "C" {
void *__real_heap_caps_malloc_base(size_t,uint32_t);
void *__real_heap_caps_calloc_base(size_t,size_t,uint32_t);
void *__real_heap_caps_realloc_base(void*,size_t,uint32_t);
void *__real_heap_caps_aligned_alloc_base(size_t,size_t,uint32_t);
}
namespace esphome::onju_wakenet::peak_trace {
// Kept out of the inactive wrappers: no large automatic objects on their fast path.
static __attribute__((noinline)) void *measure(size_t a,size_t b,size_t alignment,uint32_t caps,uint32_t op,uintptr_t caller){if(inside){switch(op){case 1:return __real_heap_caps_malloc_base(a,caps);case 2:return __real_heap_caps_calloc_base(a,b,caps);case 3:return __real_heap_caps_aligned_alloc_base(alignment,a,caps);default:return __real_heap_caps_realloc_base(reinterpret_cast<void*>(b),a,caps);}}
 inside=true;context={uint32_t(caller),uint32_t(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),current_category};void *p;
 switch(op){case 1:p=__real_heap_caps_malloc_base(a,caps);break;case 2:p=__real_heap_caps_calloc_base(a,b,caps);break;case 3:p=__real_heap_caps_aligned_alloc_base(alignment,a,caps);break;default:p=__real_heap_caps_realloc_base(reinterpret_cast<void*>(b),a,caps);break;}
 size_t n=op==2?(b&&a>SIZE_MAX/b?SIZE_MAX:a*b):a;observe(p,n,caps);data.requests++;inside=false;return p;
}
}
extern "C" {
void *IRAM_ATTR __wrap_heap_caps_malloc_base(size_t n,uint32_t c){using namespace esphome::onju_wakenet::peak_trace;if(!active())return __real_heap_caps_malloc_base(n,c);return measure(n,0,0,c,1,reinterpret_cast<uintptr_t>(__builtin_return_address(0)));}
void *IRAM_ATTR __wrap_heap_caps_calloc_base(size_t n,size_t s,uint32_t c){using namespace esphome::onju_wakenet::peak_trace;if(!active())return __real_heap_caps_calloc_base(n,s,c);return measure(n,s,0,c,2,reinterpret_cast<uintptr_t>(__builtin_return_address(0)));}
void *IRAM_ATTR __wrap_heap_caps_aligned_alloc_base(size_t a,size_t n,uint32_t c){using namespace esphome::onju_wakenet::peak_trace;if(!active())return __real_heap_caps_aligned_alloc_base(a,n,c);return measure(n,0,a,c,3,reinterpret_cast<uintptr_t>(__builtin_return_address(0)));}
void *IRAM_ATTR __wrap_heap_caps_realloc_base(void *p,size_t n,uint32_t c){using namespace esphome::onju_wakenet::peak_trace;if(!active())return __real_heap_caps_realloc_base(p,n,c);return measure(n,reinterpret_cast<size_t>(p),0,c,4,reinterpret_cast<uintptr_t>(__builtin_return_address(0)));}
// Official success hook: scalar updates only; no heap queries, logging or allocation.
void IRAM_ATTR esp_heap_trace_alloc_hook(void *p,size_t n,uint32_t c){using namespace esphome::onju_wakenet::peak_trace;if(!active())return;data.hooks++;if(!inside)data.unwrapped++;observe(p,n,c);}
}
#endif
