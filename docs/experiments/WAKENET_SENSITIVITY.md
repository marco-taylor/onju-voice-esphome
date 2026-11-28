# WakeNet10 Sensitivity (experimental)

Pinned ESP-SR 2.6.2, bb552f1a559396a17681299cb3e199a0f1a4520a, S3 p1 models
wn10_alexa and wn10_de_halloesp. This control does not use microWakeWord.

HA configuration Number **Wakeword Sensitivity**, 0–100 in integer steps.
50 retains the model defaults via the native threshold-reset API, including
both native internal threshold arrays. Higher values mean more sensitive.
For non-default values, both slots receive:

- Alexa: `0.6000 + (50 - sensitivity) * 0.002`
- Hallo ESP: `0.5909 + (50 - sensitivity) * 0.002`

This is a relative control, not a probability or calibrated detection rate.
The deliberately bounded range is narrower than native 0.4–0.9999.
25 is stricter (0.6500/0.6409), 75 more sensitive (0.5500/0.5409).
Keep 50 until recognition/false-positive testing supports another choice.

The defaults come from the pinned blob's _MODEL_INFO_ records. Codegen
verifies those records before permitting this mapping. DET_MODE_90 remains
unchanged; Detection Mode is not exposed as another control.

A separate float preference (schema key 0x574E5331, independent of legacy sensitivity) restores the desired value before WakeNet
setup. Mainloop/API writes only update the desired integer; the existing Fetch
worker applies it between native fetch calls, or before starting a new AFE.
No new task, lock, audio buffer, affinity or priority change. No recreate or
reboot for runtime changes. AFE lifetime stays owned by the existing worker.

AFE exposes no public WakeNet threshold getter or detection probability.
Successful native calls are logged once per change. The AFE wrapper confirms
valid slot presence but does not propagate every lower-level setter failure;
validated inputs and exact pinned model identity are therefore required.
Host tests do not replace real recognition/false-positive tests.
