# Experimental V4L2 submission pacing

The bfd73ad hardware test confirmed fullscreen scaling works, but some five-second windows show capture close to 60 snapshots/s, more than 60 encoder submissions/s, large cumulative send time and much lower packet output. The existing parallel encode loop skips its capture wait on keyframe demand, potentially repeatedly submitting stale images.

Set zenith_v4l2_pacing = enabled to test the new per-session policy. It applies only to the selected v4l2m2m encoder in the parallel encode loop. The default is disabled for A/B testing. The first frame requests a keyframe; subsequent recovery demand is coalesced and retained until at least the configured interval after the previous forced request (100 ms by default). Reference-frame invalidation requests also enter this path, since V4L2 does not advertise that capability. All submissions use the normal image wait (or existing static-image timeout) and a minimum interval based on the negotiated frame rate. The schedule does not catch up after a slow submission. Other encoders are unchanged.

This does not guarantee 60 delivered FPS. Strict start-to-start pacing can slightly reduce actual submission rate due to scheduling jitter. The 100 ms recovery interval is an experimental conservative choice; the first request is immediate, and later requests are not silently discarded. The patch does not change FFmpeg buffers, packetization, kernel drivers or virtual display cleanup.

Compare the same game scene, codec, bitrate, network and Moonlight client with the option off and on. Save Pipeline KMS VRAM, Pipeline V4L2/EGL and Pipeline AVCodec logs, and the client performance overlay. Check startup, recovery after real packet loss, input latency, static content, and disconnect/resume. If the stream fails to recover or throughput regresses, set the option disabled and restart after saving progress. 

Set zenith_v4l2_keyframe_interval_ms = 250 to test a longer cooldown. Accepted values are 100–1000 ms; the default is 100 ms. This applies only when zenith_v4l2_pacing is enabled and V4L2 is selected. Compare 100, 250 and 500 ms with the same workload; a longer cooldown may slow recovery after genuine packet loss. Intel VAAPI and other encoders do not use this setting.

## Follow-up: capture-buffer lifetime and Sidecar recovery

The default keyframe cooldown is 500 ms when experimental pacing is enabled.
The explicit user setting still overrides the default.

- `zenith_v4l2_detach_packets = enabled` (default): copy compressed V4L2
  packets before the first-IDR collector or transport queue can retain a
  hardware capture buffer. Disable for A/B testing. Non-V4L2 encoders are unchanged.
- `zenith_v4l2_capture_buffers = 0` (default): retain the codec's original
  capture queue size. Values 4–64 request an explicit count where FFmpeg exposes
  the option; 1–3 are clamped to 4. This is an experimental tuning knob, not a
  substitute for promptly releasing encoded buffers.
- When the requested V4L2 encoder fails validation and the previously visible
  Apple T2 Sidecar device has disappeared, wait up to five seconds for its
  dynamic device node to reappear, then retry validation once before fallback.
  This covers the observed USB reattachment during validation, not all possible
  runtime encoder failures. A successful fallback is explicitly logged.
- The package installer no longer globally enables the user service. Existing
  per-user enablement and administrator policy are preserved.

Validate on real hardware at 1080p60 with both codecs; compare the buffer
exhaustion warnings, PTS correlations, output rate, and latency before changing
the capture buffer count. The display restoration/independent-game shutdown
issue is separate and is not modified by this revision.

## Follow-up: lifecycle accounting and cheaper V4L2 capability probing

This revision keeps the tested 500 ms recovery cooldown, packet detachment
and default capture buffer allocation unchanged. Five-second PTS reports
include cumulative accepted/matched/evicted submissions, count of outstanding
records at least one second old, and age of the oldest outstanding record.
Age is descriptive only; no timestamp expires early. The existing shutdown
drain is accounted separately (matched, unmatched, no PTS, EOF/error status).
The session summary describes correlation records, not proven dropped frames;
drained packets are not sent to an ended stream. An unsuccessful drain cannot
establish that all remaining submissions were lost.

Skip V4L2 capture-display resets for formats already known to be unsupported
(4:4:4 or a codec that failed/was not tested). Retain actual H.264/HEVC
validation, real HEVC 10-bit capability probe, display-change revalidation and
existing USB recovery. Other encoders' probe logic is unchanged. No adaptive
cooldown, active-stream device reset or game-preserving Quit behavior change
in this revision; those need independent validation.

Test repeated HEVC/H.264 reconnects with both headless and extend, compare
the count of capture resets, and collect session summary lines after the
client disconnects. Do not infer packet loss from a pending PTS record alone.

## Follow-up: bounded Sidecar stream initialization recovery

The December 5 hardware benchmark recorded a Sidecar detach after capability
probing and reattachment about 2.9 seconds later. The async capture loop
previously retried failed encoder initialization without a delay, even when
the device node was missing. On Linux, with explicit v4l2m2m selection and a
positively identified Sidecar during this process lifetime, wait for its
dynamic node to return. Poll every 250 ms, allow at most three recovery
attempts within a five-second window, and stop the stream cleanly when
exhausted. The deadline bounds the decision to start another attempt, not
the duration of a blocking FFmpeg call. Runtime encode/conversion errors
end the Sidecar stream for a fresh client reconnect rather than blindly
recreating an active bitstream. Other encoders retain their existing paths.

Recheck Sidecar presence after explicit V4L2 validation even when H.264 and
HEVC SDR succeeded. If the device disappeared, retry validation once after
reattachment instead of using stale capabilities. Existing fallback policy
remains in place.

Optional: `zenith_v4l2_sidecar_sdr_only = enabled` skips the HEVC/AV1 10-bit
probe when an Apple T2 Sidecar is visible and V4L2 is explicitly selected.
Default disabled. This is intended for a machine where Sidecar is the desired
V4L2 encoder, not a generic V4L2 capability assertion; leave disabled on
systems using another V4L2 encoder. Real 8-bit H.264/HEVC probes remain.
The observed timing of detach after a failed 10-bit probe does not prove
causation. A/B test the option with the same 500 ms cooldown and workload.
No changes to keyframe pacing, packet ownership, capture buffers, display
resolution negotiation, kernel driver or power profiles.

Regression tests exercise the retry decision with simulated monotonic time:
absence, reappearance, cooldown, retry limit, hard deadline and reset.
Hardware validation: repeated codec switches at native 720p/1080p; collect
Zenith and kernel journals, confirm the SDR-only log when enabled, and
inspect recovery logs if a natural detach occurs. Do not deliberately reset
the T2 USB device during gameplay.

### Sidecar identity correction (kernel 7.3.6)

The sysfs name is t2-sidecar, while V4L2 QUERYCAP reports Apple T2 Sidecar
Encoder. Prefer the bound t2-sidecar driver, falling back to exact sysfs
names; require the dynamic device node to exist. Reject a conflicting
driver, apple-ave-enc and UVC cameras. Log the first detection once per
process. The previous name mismatch prevented both recovery and opt-in
SDR-only probing from activating. Hardware enumeration confirms NV12 only.
Recovery timing and all other encoder settings remain unchanged.
Identity regression cases cover positive and negative matches; hardware
reattachment still needs validation.

### Adaptive recovery V2 (experimental)

The optional setting `zenith_v4l2_adaptive_recovery = enabled` is off by
default. It requires existing V4L2 pacing, explicit v4l2m2m selection,
an AVCodec session and a detected Linux T2 Sidecar. It does not select
an encoder, restart hardware, alter resolution, or change the fixed
policy when disabled. Presence is not a guarantee of device selection
on mixed-V4L2 systems.

A roughly one-second encode-thread sample compares accepted and
PTS-matched submission deltas. If at least 20 frames were accepted,
a forced-keyframe grant occurred, and the deficit reaches the greater
of three submissions or 5% rounded up, temporarily increase the
configured keyframe interval by 250ms, capped at 1000ms. Two consecutive
non-triggering windows restore the base. These are conservative initial
experiment parameters, not proven optimum values. The first keyframe
remains immediate. Pending recovery is coalesced, not discarded; repeated
events cannot move the last-grant timestamp or increase the cap.
The cooldown bounds eligibility, not blocked capture/codec execution time.

With pipeline stats enabled, one-second recovery lines and a loop-exit
summary distinguish IDR and reference-invalidation mailbox events observed
by the encode thread, coalesced events, grants, and accepted/matched deltas.
Mailbox events are not raw network request counts: upstream mail can
already coalesce events, and startup/reinit can raise internal IDR events.
Grants are scheduling decisions, not accepted submissions or successful
key packets. Existing AVCodec and PTS logs measure those separately.
A deficit is not proof of a dropped frame, and the policy does not use
the lifetime outstanding count. Existing shutdown drain remains unchanged.

Validate fixed policy first on the new RPM, then enable adaptive recovery
and repeat the same workload, client overlay, codec/bitrate and network
route. Compare output deficits, actual key packets, visible recovery delay
and cooldown transitions. Revert by setting adaptive recovery to disabled.

### Independent encoder investigation

The `tools/t2/independent_encoder.py` diagnostic uses the installed system
FFmpeg, synthetic NV12 video, real-time 60 fps input, fixed bitrate and a
long GOP. Each codec is tested with no periodic forced keyframes, then
500ms and 750ms forced-keyframe schedules. No streaming client, KMS capture,
game, or network is required. The tool checks the actual selected V4L2
device in FFmpeg logs and fails closed if not confirmed as Sidecar.
It stops/restores the active user Zenith service only with explicit
`--stop-zenith`; quit the stream and save gameplay first.
It uses an isolated tracefs instance and filters v4l2_qbuf/dqbuf by device
minor, preserves raw traces, removes its instance, and records errors,
timestamp counts and trace completeness. If tracing is unavailable,
`--no-trace` is an explicit reduced diagnostic. No driver, network or
persistent encoder settings are changed.

Example: `python3 tools/t2/independent_encoder.py --stop-zenith`.
Default: both codecs, 720p60, 3.428 Mbps, 20 seconds per case.
The installed FFmpeg may not be the same library build as Zenith, and
CLI forced-frame scheduling is not an exact copy of Zenith's recovery
path. This is an isolation experiment, not a streaming performance score.
Input/output buffer timestamp multisets expose duplicate/missing
timestamps; drain markers, trace loss and codec packetization need
inspection before interpreting a difference as a lost frame.
Driver function-level firmware callback accounting is a later step;
these tracepoints do not identify firmware status or frame IDs.

With existing pipeline diagnostics enabled, Zenith now emits lifetime
requested-key vs normal accepted/matched/evicted accounting plus raw
AVCodec receive counts before first-IDR collection and post-collector
packet counts. Raw counts exclude shutdown drain (reported separately).
This preserves the previous timing and recovery policy. Requested-key
classification is by submitted frame flag, not proof of IDR production.
