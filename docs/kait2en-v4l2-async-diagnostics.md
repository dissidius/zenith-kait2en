# V4L2 asynchronous diagnostics

With zenith_pipeline_stats = enabled, the host now emits two additional aggregate lines approximately every five seconds:
- Pipeline V4L2 PTS: exact PTS matches between submitted frames and first returned packets, unmatched packets, evictions from a bounded 256-entry tracker, outstanding submissions, observed peak, matching keyframe requests/packets and CPU wall-clock submission-to-packet times.
- Pipeline V4L2 submit: buffer reclaim time, busy source copy attempts, no-free-buffer events, and time inside avcodec_send_frame, including maximum observed call duration.

These are host diagnostic correlations, not a count of delivered frames, not a hardware queue occupancy measurement, and not end-to-end latency. Multiple packets per PTS and missing PTS can affect unmatched counts. Outstanding entries can include frames the codec no longer intends to emit. No encoder buffer counts or kernel ioctls have been changed. Exact V4L2 PTS matches now restore the original capture timestamp even when diagnostics are disabled. Repeated frames, unknown PTS and evicted submissions retain the existing transport fallback; a matched submission is consumed once. The pacing option is independent of diagnostics.

Use the new lines to compare a stable scene and a slowdown with pacing disabled/enabled. If the avcodec send time dominates, inspect the pinned patched FFmpeg V4L2 queue handling and driver next; if reclamation or copying dominates, inspect ownership and EGL synchronization instead. 
