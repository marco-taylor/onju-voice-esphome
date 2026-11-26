# Experimental optional AFE VAD

Base: experimental-known-good-wakenet10-afe-nsnet2-20261126, source 4397550f044907a60b3a47b63343e3fd05106561. No production release/update-channel change.

ESP-SR 2.6.2 is pinned to bb552f1a559396a17681299cb3e199a0f1a4520a. Official sources:

- https://github.com/espressif/esp-sr/blob/bb552f1a559396a17681299cb3e199a0f1a4520a/docs/en/vadnet/README.rst
- https://github.com/espressif/esp-sr/blob/bb552f1a559396a17681299cb3e199a0f1a4520a/include/esp32s3/esp_afe_sr_iface.h
- https://github.com/espressif/esp-sr/blob/bb552f1a559396a17681299cb3e199a0f1a4520a/include/esp32s3/esp_afe_config.h
- https://github.com/espressif/esp-sr/blob/bb552f1a559396a17681299cb3e199a0f1a4520a/model/movemodel.py

VADNet1 Medium is selected through the official model-copy routine. Files: _MODEL_INFO_, vadn1_data, vadn1_index, 287,909 bytes total; all blob entries retain 16-byte alignment. License: ESP-SR Espressif MIT terms for Espressif products, with notices retained. No WN payload conversion or changes to the existing WN10/NS model payloads.

The pinned one-mic AFE implementation is a precompiled Xtensa archive. Its disassembly proves: enable_vad returns 1; disable_vad resets VAD state and returns 0; missing instance/handle returns -1. Runtime control retains allocations. VAD mode options are MODE_0 through MODE_4; energy/model thresholds and reset APIs exist, but this candidate changes none of these parameters. Firmware uses values returned by afe_config_init, without tuning.

Signal paths (16 kHz signed 16-bit mono, existing microphone):

- NS OFF / VAD OFF: AFE feed bypasses NS → ringbuffer → fetch VAD bypass → WakeNet10 → output/status.
- NS ON / VAD OFF: AFE feed NSNet2 → ringbuffer → fetch VAD bypass → WakeNet10 → output/status.
- NS OFF / VAD ON: AFE feed bypasses NS → ringbuffer → fetch VADNet1 / energy status → WakeNet10 → output/status/cache.
- NS ON / VAD ON: AFE feed NSNet2 → ringbuffer → fetch VADNet1 / energy status → WakeNet10 → output/status/cache.

In afe_fetch_with_delay, afe_vad_run_single_mic and afe_get_vad_energy are followed unconditionally by afe_wn_run_single_mic after successful input read. WakeNet tests its own enable flag, not the VAD result. Therefore VAD does not gate WakeNet inference or provide WakeNet CPU savings in this specific path. No recognition-quality gain is claimed. VAD trigger delay/cache can matter to consumers that trim speech on VAD boundaries; this firmware does not trim or gate PCM based on VAD. Existing VA uses the original microphone stream and unchanged handover.

Voice Activity Detection is an independent config switch. Default OFF; its separate NVS key is 0x56414431. NS key/default/persistence stay unchanged. Preferences save only on actual changes, using existing write batching. Native VAD calls execute only in the fetch worker between calls, because VAD processing/reset is fetch-owned. NS continues to use its established feed-worker control path. Initial desired modes apply after AFE creation and before readiness. HA state is published only after native acknowledgement. Requests while stopped wait until ordinary listening resumes; no microphone/AFE/VA restart is forced by switch control.

Sparse dump_config diagnostics expose requested/applied VAD state, native fetch vad_state and transition counter. Disabled VAD is reported as -1 rather than falsely claiming silence. No per-frame logs are added. OFF retains VAD model/state allocations; no release of resources is claimed.

AEC and AGC remain OFF. Gain, thresholds, pipeline mapping, retry and First-Feed synchronization are unchanged. Physical cold-boot persistence and spoken command tests require real user verification; host mocks and QEMU timing are explicitly not hardware evidence.
