#pragma once
namespace esphome::onju_wakenet {
inline bool valid_detection_mode(int mode) { return mode==0 || mode==1; }
inline int restored_detection_mode(int value) { return valid_detection_mode(value)?value:0; }
inline bool detection_mode_restart_required(int desired,int loaded) { return loaded>=0 && desired!=loaded; }
}
