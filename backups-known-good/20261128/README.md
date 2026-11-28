# Onju experimental Known-Good — 2026-11-28

Source commit: 129a52c9654d44e952005368d38f9c7e12d3d858. Exact retained installed OTA and factory application, not a rebuild. Factory starts at 0x0; its application at 0x10000 is byte-identical to OTA. Verify SHA256SUMS before use. No flashing performed by this backup. No release or production channel update.

Hardware scope: pinned Feed core0 / Fetch core1 at priority3, Wi-Fi/lwIP PSRAM, healthy repeated Assist recoveries in preceding tests; native microphone AGC, guarded manual gain, sensitivity and offline-listening behavior retained. Latest user-triggered reboot verified VAD desired OFF / loaded OFF, local listening, worker1/1, ring93.7–100%, zero drops and cleared HA notice. Prior sporadic unpinned ring-full is not claimed universally solved. 24KiB precheck remains experimental, not a guaranteed production minimum.

## Restore

Checkout the Known-Good tag to reproduce source; use the retained binary for the exact tested build. Bootstrap pinned SDK with existing tools. Runtime preferences are not encoded in OTA; restore settings listed in provenance.json through the normal UI. Existing NVS/credentials are intentionally not published.

HA references preserve actual helper logic; ONJU_DEVICE_ID must be replaced with the existing installation's device ID. Entity/registry/entry IDs in references identify objects and are not portable import instructions: use supported Template/input_boolean/input_text/config flows, selecting the target existing device; never overwrite HA storage files. Restore only the supplied custom integration, its one-entity config entry, the manual-gain Template Number (availability tied to Auto Gain), pending/seen helpers and restart notification automation. Existing generic preparation/test tools describe helper setup. VAD's registry name override is “VAD – Neustart erforderlich”.

The notification never calls reboot. Only a new valid device boot marker plus confirmed native restart-needed OFF clears accumulated pending. User explicitly presses the native “Jetzt neu starten” button under Configuration.

No secrets, Wi-Fi credentials, authentication tokens, device flash/NVS dump or private runtime logs included. Firmware ELF is retained for exact section/symbol analysis.
