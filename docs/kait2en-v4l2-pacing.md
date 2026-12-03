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
