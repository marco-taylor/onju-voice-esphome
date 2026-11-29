# WakeNet10 detection mode (experimental)

Pinned ESP-SR2.6.2 bb552f1a559396a17681299cb3e199a0f1a4520a exposes
DET_MODE_90 (Normal) and DET_MODE_95 (Aggressive) for the one-microphone
path. The AFE configuration has one wakenet_mode for both model slots.
There is no public runtime detection-mode setter in this pinned interface.

The configuration Select `Wakeword Erkennungsmodus` offers Normal/Aggressiv.
Default Normal. An independent uint8 preference key0x574E4D31 stores the wish;
invalid saved values fall back to Normal. Setup snapshots the boot wish.
All later recovery creates use that boot snapshot, not a pending HA change.
Changing the Select never restarts/recreates AFE. The user must restart.
The diagnostic loaded state is confirmed only after native create/slot and
postcheck validation; failed initial create remains unconfirmed.

Sensitivity is independent. Mapping and preference are unchanged. At50,
Normal retains the original native reset path. Aggressive explicitly applies
the Normal reference thresholds0.6000/0.5909 so the mode cannot silently
substitute different native defaults. Other values use the identical mapping
in both modes. Manufacturer statements about an increased false-alarm rate
for Aggressive are not a calibrated guarantee for this fixed-threshold policy.

The existing HA restart notification is extended to the additional mismatch,
with the same accumulated latch and user-operated restart button. Clearing
requires a new boot token, both mismatch indicators off, and a confirmed
loaded mode. No automatic restart. VAD logic itself remains unchanged.

No priority, affinity, buffer, AGC, VAD/NS/AEC, model payload, network memory
policy, guard or HA-offline lifecycle change is part of this feature.
Hardware status is documented separately; selection while Normal is loaded
does not by itself validate native Aggressive initialization.
