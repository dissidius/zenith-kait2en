# Resumable Linux virtual-display sessions (experimental)

With the default zenith_vdd_keep_on_disconnect = disabled, existing automatic restore on last disconnect is unchanged. With zenith_vdd_keep_on_disconnect = enabled, a normal transport disconnect retains the active app and virtual output rather than calling proc::terminate. Use Moonlight Resume to reconnect. Explicit Quit App (/cancel), app exit, or stopping Zenith still invokes normal cleanup; the existing systemd recovery hooks remain in place. A client that sends /cancel when leaving the stream is explicitly ending the session, not pausing it.

**Important:** Headless mode may leave the physical laptop panel dark until you quit the app or restore/stop Zenith. Enable only when remote reconnection is desired and a local recovery path exists (SSH or a VT). Do not restart the service with unsaved work in the game. Use this option as an opt-in diagnostic, not as a guarantee that a game can survive physical display removal. If a retained VDD disappears, T2 resume rejects a missing target rather than intentionally falling back to a physical monitor. A change in requested stream dimensions does not recreate the retained display; resume at the same mode.

## Acceptance tests

1. With the option disabled, disconnect Headless and verify the physical desktop is restored as before.
2. Enable the option, start Headless, launch a game manually, then Disconnect (not Quit App). Verify the game survives, the VDD stays active, and Resume streams the same game. Test Extend as well.
3. Explicitly Quit App and verify the physical display is restored and the VDD removed. The game may still react to display removal; do not use unsaved progress for this test.
4. Stop Zenith from SSH and check the native service recovery hook restores the desktop. Test a failed initial connection and a failed resume with an externally removed VDD.

This is the first lifecycle change; graceful migration to a physical output without closing a fullscreen game is separate and is not implemented by this option.
