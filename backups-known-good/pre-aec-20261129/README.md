# Pre-AEC experimental Known-Good backup — 2026-11-29

This snapshot preserves the exact installed firmware before any AEC integration.
It is an experimental restore point, not a release or a claim that false wakewords,
all recovery paths, or the native clean() hypothesis have been resolved.

Source commit: ba7f4910d42a2ff8338033e7b1547b386a7505e2.

Features preserved: WakeNet10 Alexa and Hallo ESP; Feed Core 0 / Fetch Core 1,
priority 3/3; Wi-Fi/lwIP allocation preference for PSRAM; optional Auto Gain and
protected manual gain; persistent sensitivity; boot-latched detection mode;
run/generation-owned recovery; HA offline/reconnect handling; 24-KiB contiguous
pre/post-create test guards. No AEC reference, cooldown, or rearm gate is added.

Last verified productive settings: sensitivity 50, detection mode Aggressiv,
manual gain 4, Auto Gain OFF. The existing model blob also contains NSNet2 and
VADNet1 Medium. Runtime preferences are not included in an application image.

## Exact artifacts

- ./backups-known-good/pre-aec-20261129/onju.application.bin is the exact installed
  application, SHA256 1d39aba1b316c5731013754bd8f007a5f77f623308a786a46f0a4685b9d03c7a.
- ./backups-known-good/pre-aec-20261129/firmware.elf is its linked debugging ELF.
- ./backups-known-good/pre-aec-20261129/partition-table.bin records the existing
  partition layout. Do not replace the partition table merely to restore an app.
- ./backups-known-good/pre-aec-20261129/SHA256SUMS covers these artifacts.

## Important diagnostic-boot restoration caveat

The installed firmware includes a one-shot exclusive native test component.
The current device runs normal audio because its persistent normal-boot permission
is already set to 2 (preference key 0x574E5432). The exact binary is intentionally
preserved, not silently rebuilt with different behavior.

On the existing device with intact preferences, restoring this app retains that
normal-boot permission. A factory erase or another board with no such permission
will instead remain in diagnostic HOLD. No productive audio starts in that case.
Do NOT start the native selftest to leave HOLD. The existing service
native_selftest_arm_normal_boot only persists permission for a future normal boot;
it does not reboot. Invoking that action and the subsequent restart requires the
applicable operator authorization. No restore, erase, selftest or restart is
performed as part of creating this backup.

The clean() A/B result remains INCONCLUSIVE. No third native test is authorized.
No device-specific secrets, private logs, HA credentials or Wi-Fi credentials are
part of this backup. Models/SDK remain pinned by the existing bootstrap metadata;
no ESP-SR upgrade is implied. Existing main, releases and Known-Good tags are kept.

## Current HA configuration references

The current HA template-number and category config entries, the current combined
VAD/detection-mode restart notification automation, and the unchanged local
category extension are included under ./backups-known-good/pre-aec-20261129/ha/.
Device IDs are replaced by ONJU_DEVICE_ID. These are restoration references,
not files to overwrite blindly into a running HA instance. Existing helper
entities referenced by the automation must be retained/recreated by their names.
The exact archived app is unchanged by this metadata-completeness addition.
