# Hyprland privacy and lifecycle integration tests

Use an isolated test desktop with a working session locker, two outputs,
dummy windows and the matching normal plugin build. Record the Hyprland
commit, plugin commit and results. Do not use real confidential text.

1. **Scope:** Put a window titled `second-only` on the second output. Open
   on the first. Check both the grid and tape and search for `second-only`:
   no result. Repeat with an invalid scope. Set `monitor_scope = "all"`,
   reopen, and confirm the window now appears. Move its workspace between
   outputs with the overview open and check that the default scope follows
   ownership after restoring `current` and reopening.
2. **Session lock:** Schedule the test desktop's normal locker, then open
   the overview in filter mode and type `test-query`. Lock during key repeat.
   Confirm only the locker is visible on both outputs and receives input.
   Try overview bindings and the configured swipe while locked. Unlock:
   no overview, selection change, stuck input or repeated action. Open a
   fresh filter and verify the query is empty. Repeat during drag, opening
   and closing animations, and with a partially completed opening gesture.
3. **Capture:** With a test observer sharing the first output, check that
   other-output previews are absent at default scope. Confirm inactive
   workspaces on the first output are visible. Stop sharing.
4. **Lifecycle:** With the overview open, disconnect its output. Verify
   input returns to normal. Reload configuration, unload and reload the
   plugin using the same loading method, both idle and during filtering.
   Verify bindings fire once, custom overrides survive locking, the cursor
   is restored and no filter text appears in plugin logs.
