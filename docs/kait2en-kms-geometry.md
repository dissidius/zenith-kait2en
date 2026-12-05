# KMS fullscreen source geometry (experimental V4L2/EGL fix)

The Retina test showed a 3072x1920 physical output alternating with a 1536x960 framebuffer at 200% GNOME scale. The converter previously tried to copy the full display rectangle from the smaller source, and each framebuffer dimension change requested capture reinitialization.

The V4L2/EGL VRAM capture path now checks the current DRM plane's FB_ID, CRTC_ID, SRC_* (16.16 fixed point), CRTC_* destination and rotation, and the current CRTC mode dimensions. A full texture covering the unchanged output is sampled at normalized coordinates rather than copied as though it were display-sized. The cursor pass retains display-space positioning. Verified full-output framebuffer size changes no longer reinitialize capture. If the geometry cannot be verified, or the output size changed, the preexisting reinitialization path remains. Cropped/rotated/multi-plane composition and other encoder backends are not generalized by this change. The additional DRM queries on scaled sources need performance validation.

## Hardware acceptance

- Keep clipboard_sync disabled for comparisons. Native 3072x1920 at 200%, 150% and 100%; launch/leave a fullscreen game with Desktop streaming. Compare the whole game image on host and phone (normal aspect-ratio letterboxing is expected).
- At 200%, check for KMS fullscreen source resized ... retaining ... capture geometry instead of repeated encoder initialization. Verify cursor positioning. Switch the actual physical display resolution and confirm capture reinitializes correctly.
- Repeat with Extend and Headless, then native 1920x1080 at 100%. Check for visual regressions, input mapping, FPS, and encoder errors. A smaller framebuffer is not sufficient by itself to assume full-output geometry; unsupported cases deliberately keep existing behavior.
