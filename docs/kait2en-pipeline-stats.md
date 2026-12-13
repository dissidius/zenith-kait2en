# Pipeline diagnostics

Set zenith_pipeline_stats = enabled and restart Zenith. This is opt-in and emits bounded aggregate logs at approximately five-second intervals during active capture/encoding. Search for Pipeline KMS VRAM, Pipeline V4L2/EGL and Pipeline AVCodec. KMS successful snapshots include repeated content; AVCodec packets/s is a packet rate, not guaranteed distinct frames/s. V4L2 conversion timing is CPU-side elapsed time including output-buffer selection, not a GPU completion fence or end-to-end latency. AVCodec send/drain total time is measured separately and older-PTS packets show asynchronous behavior. Key submissions are requests made to the encoder, not necessarily every incoming Moonlight IDR request. No rate limits, buffer sizing or packet scheduling changes are made. Keyframe errors are only logged when PTS matches the current submission; delayed requests are not fully tracked by this patch.

Compare a steady scene and a demanding scene with identical resolution, FPS, codec, bitrate and client. Capture client overlay statistics at the same time. Explicit encoder fallback is now reported at warning level after probing; automatic fallback is still allowed. Do not interpret a configured encoder name as proof that it is active.

Disable the diagnostic option again after testing. No user input contents or video payloads are logged by these counters.
