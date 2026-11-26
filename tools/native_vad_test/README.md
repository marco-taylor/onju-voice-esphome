# Native VADNet1 / NSNet2 creation test

Experimental ESP32-S3 test using the exact pinned ESP-SR Xtensa archives, the generated Application blob and the official model interfaces. No DSP implementation is mocked. The test checks native NSNet2 and VADNet1 Medium lookup, creation, processing and destruction. It does not substitute for real Onju AFE/WakeNet hardware validation; QEMU timing is not a hardware performance metric.

Build with ESP-IDF 5.5.6 and the pinned SDK bootstrapped by ./tools/bootstrap_sdk.py and ./tools/bootstrap_wakenet.py. Project path: ./tools/native_vad_test/. Model path defaults to the generated experimental blob. The native WakeNet10 creation proof remains the previously hardware-validated unchanged model payloads; the emulator has known AES/GDMA limitations for WakeNet10.
