#pragma once
#include "esphome/core/component.h"
#include "esphome/core/preferences.h"
#include "esphome/components/onju_wakenet/pinned_task.h"
#include "guard.h"
namespace esphome::onju_native_selftest {
class SelfTest:public Component {
 public:
 void set_data(const uint8_t *blob,const uint8_t *wav,size_t length){blob_=blob;wav_=wav;length_=length;}
 float get_setup_priority() const override{return setup_priority::HARDWARE;}
 void setup() override;
 void loop() override;
 void dump_config() override;
 void start_test();
 void arm_normal_boot(); // Does not reboot or release the current diagnostic boot.
 protected:
 static void worker(void *arg);
 void run();
 bool memory(const char *stage,bool guard=false);
 const uint8_t *blob_{nullptr},*wav_{nullptr};size_t length_{0};
 onju_wakenet::PinnedTask task_;
 ESPPreferenceObject pref_;
 uint8_t saved_{0}; // 0=not started, 1=consumed/HOLD, 2=explicit next-boot normal permission
 std::atomic<bool> done_{false},active_{false};
 bool attempted_{false};
};
}
