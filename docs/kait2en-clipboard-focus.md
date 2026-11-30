# GNOME Wayland clipboard focus regression

On the KAIT2EN GNOME Wayland host, fullscreen games minimized only during an active stream. Disabling keyboard, mouse and controller input did not help; disabling clipboard_sync did. The Linux clipboard fallback repeatedly ran wl-paste without data-control, which can require a focusable surface.

The Linux backend now requires the existing data-control probe to succeed before advertising or accessing the Wayland clipboard. Unsupported Wayland compositors no longer fall back to polling or XWayland. Native X11 polling remains available. This is a capability-based compatibility fix, not a new GNOME clipboard backend.

## Hardware acceptance

- GNOME Wayland: enable clipboard_sync and all three remote input categories, restart Zenith, stream Desktop/Extend/Headless and launch a fullscreen game. It must remain foregrounded. No clipboard polling should run and sync should not be advertised.
- A Wayland compositor with working wl-paste --watch: verify bidirectional clipboard sync and no fullscreen interruption.
- Native X11: verify existing bidirectional clipboard support.
- Explicit clipboard_sync = disabled must still suppress synchronization on all hosts.

If testing fails, retain clipboard_sync = disabled. GNOME-compatible background clipboard access requires a separate implementation.
