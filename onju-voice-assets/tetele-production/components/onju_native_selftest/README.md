# Exclusive WakeNet10 diagnostic boot

Official technical sample (human/TTS origin unknown): Espressif ESP-Skainet commit 97885d425d951b41a50747e2c33743d0e233a3e3, tools/generate_audio_file/alexa.wav. SHA256 c3e11ccc3a479471a8248a208ef9f99a2ba0f185076d99f7fa4d25ce379e6033. See SAMPLE-LICENSE (Espressif-products restriction). 16000 Hz PCM16LE mono, 32160 samples.

This build defaults to exclusive HOLD before component setup. API action native_selftest_start starts at most once, with a synced NVS latch before native calls. A reset cannot rerun it or enable production. No production AFE, microphone, pipeline, VA start, or startup retry is admitted. One temporary 8192-byte-stack task at priority 3/core 1; freed after completion. Native lazy ESP-DL workers may remain as in production.

Attempt 2 uses diagnostic-only preference identity 0x574E5432 (attempt 1 remains consumed at 0x574E5431). Per the latest authorized protocol, CONTROL and A1-A5 share one private wn10_alexa instance; B1-B5 use one fresh instance; DET_MODE_95 and threshold .56 only on those instances. A/B only after CONTROL DETECT. 32 zero lead frames, 63 sample frames (last padded by 96 zeros), 32 zero tail frames. All 127 frames processed, 32-ms pacing. No resampling/amplitude change. No clean in A; exactly four intercycle clean calls in B.

No normal startup or reboot occurs at completion. After separate user authorization only, native_selftest_arm_normal_boot permits a future normal boot without releasing the current HOLD. It does not reboot. No release/production recommendation.

Readback guards reproduce the pinned native float32 scaling bit-for-bit. Compact fixed result/snapshot records are retained for mainloop/API reporting after the temporary worker is freed; no PCM/trace history is retained. Productive audio remains in HOLD.
