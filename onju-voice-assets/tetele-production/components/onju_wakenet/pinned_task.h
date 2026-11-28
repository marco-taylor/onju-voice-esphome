#pragma once
#include "esphome/core/static_task.h"
namespace esphome::onju_wakenet {
// Same ESPHome StaticTask allocation/deallocation; only creation affinity differs.
class PinnedTask final : public StaticTask {
 public:
bool create(TaskFunction_t fn, const char *name, uint32_t stack_size, void *param, UBaseType_t priority,
                        bool use_psram, BaseType_t core) {
  if (this->handle_ != nullptr) {
    // Task is already created; must call destroy() first
    return false;
  }

  if (this->stack_buffer_ != nullptr && (stack_size > this->stack_size_ || use_psram != this->use_psram_)) {
    // Existing buffer is too small or wrong memory type; free it to reallocate below
    this->stack_buffer_.reset();
  }

  if (this->stack_buffer_ == nullptr) {
    this->stack_size_ = stack_size;
    this->use_psram_ = use_psram;
    RAMAllocator<StackType_t> allocator(use_psram ? RAMAllocator<StackType_t>::ALLOC_EXTERNAL
                                                  : RAMAllocator<StackType_t>::ALLOC_INTERNAL);
    this->stack_buffer_ = allocator.make_unique_array_for_overwrite(stack_size);
  }
  if (this->stack_buffer_ == nullptr) {
    return false;
  }

  if (this->tcb_ == nullptr) {
    RAMAllocator<StaticTask_t> allocator(RAMAllocator<StaticTask_t>::ALLOC_INTERNAL);
    this->tcb_ = allocator.make_unique();
  }
  if (this->tcb_ == nullptr) {
    this->deallocate();
    return false;
  }

  this->handle_ =
      xTaskCreateStaticPinnedToCore(fn, name, this->stack_size_, param, priority, this->stack_buffer_.get(), this->tcb_.get(), core);
  if (this->handle_ == nullptr) {
    this->deallocate();
    return false;
  }
  return true;
}

};
}
static_assert(sizeof(esphome::onju_wakenet::PinnedTask)==sizeof(esphome::StaticTask), "Pinning adds no task storage");
