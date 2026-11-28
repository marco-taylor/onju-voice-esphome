# Manual gain on Home Assistant's device page

The device keeps the original `Mikrofon-Gain` Number internal at boot. Its name,
ID and float preference are retained; making it internal does not reset the
stored manual value. It still rejects writes before application or persistence
while native Auto Gain is active.

The read-only `Manueller Gain gespeichert` sensor publishes the authoritative
manual value on Number state events (including restoration), without polling.
The `set_manual_microphone_gain` API action accepts a float and routes it through
the same guard and range validation. It does not bypass the Number component.

Use an official Home Assistant Template Number helper, linked to this physical
device, as the only exposed manual-gain Number. Configure these fields with the
actual entity/service IDs from the target installation:

- Name: Mikrofon-Gain
- Minimum: 0; maximum: 5; step: 1
- State: `{{ states('sensor.REPLACE_saved_manual_gain') }}`
- Availability: `{{ is_state('switch.REPLACE_auto_gain', 'off') and is_number(states('sensor.REPLACE_saved_manual_gain')) }}`
- Set value: condition that Auto Gain is OFF, then call the device's
  `esphome.REPLACE_set_manual_microphone_gain` action with `gain: '{{ value }}'`.
- Device: select the same Onju Voice device.

Do not use optimistic state. The sensor remains authoritative. With Auto Gain
ON, the helper is genuinely unavailable, which disables the standard number
controls on the automatic device page. When OFF, the stored value is restored
as the helper's state and normal controls become available.

Remove the obsolete ESPHome Number registry entry only after verifying that the
new firmware no longer advertises that Number. Back up the old registry entry
first. The helper may then use the previous entity ID to preserve dashboard and
automation references. Do not merely mark the old entry hidden: Home Assistant's
automatic device page can still render hidden entries.

No DSP, AGC, audio, task, guard, or recovery behavior is changed by this bridge.
