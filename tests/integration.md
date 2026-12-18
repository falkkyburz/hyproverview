# Hyprland privacy and lifecycle integration tests

Use an isolated test desktop with a working session locker, two outputs,
dummy windows and the matching normal plugin build. Record the Hyprland
commit, plugin commit and results. Do not use real confidential text.

1. **Scope:** Put a window titled `second-only` on the second output. Open
   with `monitor_scope = "current"` on the first output: the grid, search and
   tape do not include it. Repeat with an invalid scope. With
   `monitor_scope = "per-monitor"`, the first output's grid and search still
   exclude `second-only`, but every output's workspace tape lists the second
   output's workspace and can target it. Set `monitor_scope = "all"`, reopen,
   and confirm the window appears in the combined grid. Set
   `monitor_scope = "all-monitors"`, reopen, and confirm the overview appears
   on both outputs with `second-only` visible in each combined grid and
   filterable from either output; accepting on one output dismisses both.
   Move its workspace between outputs with the overview open and check that
   the default scope includes all workspaces while only opening on the invoked
   monitor, and that `current` follows ownership after reopening.
2. **Session lock:** Schedule the test desktop's normal locker, then open
   the overview in filter mode and type `test-query`. Lock during key repeat.
   Confirm only the locker is visible on both outputs and receives input.
   Try overview bindings and the configured swipe while locked. Unlock:
   no overview, selection change, stuck input or repeated action. Open a
   fresh filter and verify the query is empty. Repeat during drag, opening
   and closing animations, and with a partially completed `hl.gesture` callback.
3. **Capture:** With a test observer sharing the first output, check that
   other-output previews are absent with `monitor_scope = "current"`. Confirm
   inactive workspaces on the first output are visible. Stop sharing.
4. **Lifecycle:** With the overview open, disconnect its output. Verify
   input returns to normal. Reload configuration, unload and reload the
   plugin using the same loading method, both idle and during filtering.
   Verify bindings fire once, custom overrides survive locking, the cursor
    is restored and no filter text appears in plugin logs.
5. **Search:** Put a terminal on workspace `42` and another on `name:büro`.
   Open in filter mode and verify the query starts empty. Type `terminal büro`
   and verify only the named workspace matches. Search `terminal studio`,
   rename `42` to `studio` without closing the overview and check that the
   result appears. Search `terminal 42` to confirm that the number still
   matches.
6. **Direct workspace numbers:** Open the overview in navigation mode and
   press `1`–`9`; confirm it switches to that numbered workspace and closes,
   including creating a missing workspace. Confirm digits type a filter instead
   in filter mode.
7. **Monitor labels:** Open in `monitor_scope = "all"` and verify monitor labels
   are hidden by default. Set `tape_monitor_label = "name"` and verify names
   appear on combined workspace tiles, including when refreshing live. Set
   `tape_monitor_label = "number"` and verify compact `M1 : 1`-style labels use
   1-based monitor numbers instead.
8. **Grid scope:** Repeat with `only_current_workspace=true` on a different
   workspace. Confirm no matches, then switch to `42` and verify the result
   appears. Drop it on another workspace and verify it leaves the grid but
   remains on the tape. Close and reopen with `open filter` and verify an
   empty query. Repeat with `per-monitor` and different active workspaces.
