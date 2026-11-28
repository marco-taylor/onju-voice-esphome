# Restart-required UI (prepared; not deployed)

Only Voice Activity Detection (the VADNet1 enable/disable wish) requires a
physical Onju restart. WakeNet snapshots vad_requested_ into vad_boot_loaded_
once in setup. Every AFE recreate uses the same boot snapshot. The existing
native indicator compares the requested and successfully loaded values.
Do not change that audio or lifecycle behavior for this UI feature.

All other exposed configuration options are runtime/next-use settings:
assist pipeline 1/2, STT pause detection, wakeword slots 1/2, Auto Gain,
manual gain, Wakeword Sensitivity, NS, Mute, Timer LED, wakeword confirmation
sound, listening light, assist-start delay, and touch threshold.

HA entity-name override for VAD: `VAD – Neustart erforderlich`. It preserves
entity ID and config category. No device setting changes are needed for that.

Prepared firmware adds only the standard restart button `Jetzt neu starten`
(config category) and a diagnostic text sensor `Neustart-Kennung`, populated
once in on_boot from two random uint32 values. A normal API reconnect does
not regenerate it. No periodic sensor update, new task or audio buffer.
The random boot marker is an instance identifier, not a credential.

Prepared HA automation uses a restored pending boolean and last-boot string.
Only the targeted device's valid new boot marker plus an OFF native VAD
restart indicator clears the pending flag. Unknown/unavailable/reconnect,
HA startup and other devices cannot clear it. No action invokes restart.

The accumulated notice remains pending even if a user reverts a changed
wish within the same boot, per the requested "only a real reboot clears"
policy. The existing native VAD indicator continues to show desired != loaded;
the new read-only HA helper displays the separate accumulated pending state.

One persistent_notification ID updates the same notification. Its title is
`Onju Voice Küche – Neustart erforderlich`. There is no native action-button
field in HA 2026.11.3 persistent_notification.create. A Markdown navigation
link opens the automatic device page; the user explicitly presses the native
restart button there. It is not a disguised action link or an automatic reboot.

Tools prepare_onju_restart_notice.cjs and test_onju_restart_notice.py generate
and test the HA automation. The latter runs the actual installed HA engine
in an isolated temporary HomeAssistant instance, not the live instance.

Deployment needs explicit OTA approval after the pre-OTA report. No OTA or
physical restart is authorized by this preparation alone. After OTA: enroll
the new boot marker, install helpers/automation, verify real device UI and
notification, test VAD ON -> OFF -> ON, then let the user initiate ONE restart.
This preserves VAD ON after restart while testing accumulated changes.
Verify fresh boot marker, loaded VAD, cleared pending notification, stable
listening, and unchanged Auto-Gain/Gain UI. Never reset pending merely because
HA/API reconnects. No release or Known-Good update.
