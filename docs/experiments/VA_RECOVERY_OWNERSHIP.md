# VA recovery ownership

A late error/end recovery could call the old YAML's unconditional WakeNet stop
while its predecessor had already returned from asynchronous start. Its early
exit required the microphone to be running, so an AFE in startup was vulnerable.
A host reproduction uses the actual old guard and real WakeNet lifecycle, with
native DSP mocked. This proves the path, not the unrecorded historical Gen11
callback identity.

The local VA run sequence is incremented on accepted request_start. Its source
AFE generation is captured there, not when a possibly delayed terminal callback
arrives. Deferred ERROR/END closures carry the original run sequence. It is a
boot-local identifier, not the HA pipeline UUID. No API pointer is retained by
the new coordinator. Each run can obtain one recovery owner. Late callbacks
cannot stop a newer generation, and repeated errors cannot replay the tone.

The mainloop-only onju_recovery component waits for VA/media/handover release,
retains the existing one-second error-tone hold, then performs a guarded source
stop/drain and one asynchronous start. It remains busy until valid AFE, ready,
microphone RUNNING, current-generation PCM/feed/fetch and exactly one of each
worker are confirmed. Startup abort/timeout is an explicit FAILED state; there
is no unbounded retry. A foreign newer generation is observed, never destroyed.
Normal long TTS is not interrupted by a new recovery deadline.

Healthy offline listening/reconnect continues using the existing HA-offline
policy. An active disconnect joins the owner; it cannot cancel its new target.
Non-VA handover/timer recovery requests use the same coordinator. The existing
startup helper defers while the coordinator owns recovery.

Cleanup clears ready and logs one completion. A first-stop log records reason
and generation; coordinator logs record run, request, owner, target and result.
No per-frame logging, allocation hook, new RTOS task or audio buffer is added.
Audio algorithms, thresholds, mode, gain, affinity, priorities and guards are
unchanged. Runtime tests must distinguish the normal path and actual
stt-no-text-recognized path; no simulated host result is hardware validation.
