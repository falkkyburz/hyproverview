# hyproverview

`hyproverview` is an experimental Hyprland plugin providing a combined overview:

- a workspace tape on any screen edge with live workspace application thumbnails
  (or a low-GPU schematic fallback via `tape_live_previews = 0`)
- a `hyprwinview`-style grid of all windows below it (live window textures rendered on demand)
- type-to-filter, keyboard navigation, focus and bring-to-current-workspace
- dragging a window tile onto a workspace tape tile moves the window to that
  workspace at workspace granularity, independent of the target layout
- the workspace tape centers the whole row when it fits; otherwise it centers
  the selected workspace, stopping at the first and last margins
- clicking a workspace tile closes the overview and switches its owning monitor to that workspace
- clicking a window tile closes the overview, switches to that window's workspace, and focuses the window

By default the overview opens only on the focused monitor and includes windows
and workspaces from all monitors. A dot marks each monitor's active workspaces
independently of the selection border. Live thumbnails fit each source monitor's aspect ratio into
the tape. Only visible tiles are rendered. The grid displays at most `max_windows`
previews (default 64, clamped to 1-128); filtering still searches every window, and a
"Showing X of Y" prompt notes when results are truncated. The grid chooses the row and column
counts that give the largest total preview area for the current window shapes.

Workspace tape tiles render each workspace's actual application windows scaled
into the thumbnail (`tape_live_previews = 1`, default), together with the source
monitor's bottom and top layer surfaces (such as bars and docks). Because layer
surfaces belong to the monitor rather than a workspace, inactive workspace
thumbnails show the monitor's current bar contents. Overlay layers are excluded.
Set `tape_live_previews = 0` for a low-GPU schematic fallback using flat window
rectangles. The overview is event-driven once its open/close animation settles
(it does not force a refresh every frame). The overview background renders the
monitor wallpaper/background layer surfaces (e.g. hyprpaper) instead of showing
the workspace behind it; the configured `background` color is an optional
translucent dim over that wallpaper. `background_blur` defaults to `1` live
blur pass before the dim. Set it to `0` to disable blur; non-zero values enable
one live blur pass. Each uses Hyprland's configured blur provider and pass count.
The tape caches workspace membership, then samples current window geometry
and textures for visible tiles when Hyprland repaints. It does not poll
inactive workspaces or force clients to produce frames.
Border widths and corner radii are scaled by
the monitor's scale factor. Window tiles use the scaled
render hooks from `hyprwinview`. Higher-fidelity cached workspace thumbnails can
be added later behind the same UI. The plugin is based on ideas and code from the
abandoned Hyprland overview PR (#15898) and `hyprwinview`; see `licenses/`.

## Privacy and screen sharing

When sharing a monitor, everyone watching may see previews, titles and filter
text from the overview, including inactive workspaces on that monitor. By
default `monitor_scope = "all"` also brings in other monitors' windows and
workspaces even though the overview only opens on the focused monitor,
`monitor_scope = "all-monitors"` renders it on every monitor, and
`monitor_scope = "per-monitor"` shows live workspace thumbnails from all
monitors on every tape. Disabling live tape previews does **not** hide
the window grid. Share a single application or pause sharing before opening the
overview if other content is sensitive.

Session lock dismisses the overview immediately. Unlocking does not restore
the overview or its search. The plugin does not log filter text.

## Install and update with hyprpm

Building requires Hyprtoolkit 0.8 or newer alongside the matching Hyprland
development headers. The filter uses Hyprland's embedded toolkit backend.
If that backend is unavailable, the overview uses its plain text prompt.

```sh
hyprpm add https://github.com/falkkyburz/hyproverview.git
hyprpm enable hyproverview
```

Load enabled plugins on startup in `hyprland.lua`:

```lua
hl.on("hyprland.start", function() hl.exec_cmd("hyprpm reload") end)
```

For updates run `hyprpm update` and `hyprpm reload`. Use only one loading
method; a manually loaded copy can prevent the managed build from loading.

## Local development build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j2
```

Hyprland 0.57 removed plugin string dispatchers, so use the Lua API.

For a build using the pinned Hyprland and toolchain, run
`nix build --no-update-lock-file .#default`. Repeat with `--rebuild` to
compare the output. The plugin must match the running compositor's ABI.
Use `nix build -L .#checks.x86_64-linux.unit-tests` for a sanitizer build
and tests, or configure CMake with `-DHYPRO_SANITIZE=ON -DBUILD_TESTING=ON`
in a separate build directory and run `ctest --test-dir <directory>`.
See [compositor integration tests](tests/integration.md) for runtime checks.

## Lua API

```lua
hl.bind("SUPER + Tab", function() hl.plugin.hyproverview.overview("toggle") end)
-- Open ready to type, without pressing / first:
hl.bind("SUPER + Space", function() hl.plugin.hyproverview.overview("toggle filter") end)
hl.bind("SUPER + SHIFT + Tab", function() hl.plugin.hyproverview.overview("toggle other-workspaces") end)
hl.bind("SUPER + Return", function() hl.plugin.hyproverview.overview("select") end)
hl.bind("SUPER + SHIFT + Return", function() hl.plugin.hyproverview.overview("bring") end)
```

`hl.plugin.hyproverview.overview(...)` accepts the same action/option strings as
the dispatcher (`toggle`, `open`, `close`, `select`, `bring`, `bring-replace`,
`toggle-filter`, `other-workspaces`, `only-current-workspace`, `filter`,
`default-action=bring`, etc.) or an options table:

```lua
hl.bind("SUPER + F", function()
    hl.plugin.hyproverview.overview({
        action = "open",
        only_current_workspace = true,
    })
end)
```

Search matches every space-separated token across window titles, app IDs,
workspace names and numbered workspace IDs. For example, `firefox work`
matches Firefox on a workspace named `work`. Every overview starts with an
empty query; `filter_mode = true` starts with the search box focused.

`only_current_workspace = true` limits the grid to the view's active workspace
and follows workspace changes. In `per-monitor` and `all-monitors` modes this is local to each
output. The tape still shows other workspaces for switching and drops.
`current-workspace` keeps its original meaning: include the current workspace
alongside the others. `other-workspaces` (`exclude_current_workspace = true`)
conflicts with `only-current-workspace`. The table also accepts `default_action`.

`hl.plugin.hyproverview.navigate(direction)` accepts `left`, `right`, `up`,
`down`, `workspace_left`, `workspace_right`, `accept`, or `close`.

`hl.plugin.hyproverview.configure({ keys = { ... } })` overrides key bindings.

## Input

Every input mode works on its own and in combination:

### Keyboard only

- Open/close via a Lua binding, e.g. `hl.plugin.hyproverview.overview("toggle")`.
- There is a single active selection at a time: either a workspace tile or a
  window preview. Pointer hover, window navigation (keyboard or 3-finger
  gesture), and workspace changes all move the active selection.
- `Return`/`space` acts on the active selection: it focuses/closes on the
  selected window, or switches to and closes on the selected workspace.
- `Tab` / `Shift+Tab` switches focus between the grid and the workspace tape,
  including while filtering. On the tape, Left/Right (Up/Down for a side tape) browses without switching
  workspaces; `Return` confirms. Tab back to resume the previous window selection.
- Arrow keys / WASD move the window grid selection when the grid has focus.
- Hold a navigation key or Backspace to repeat using the keyboard's Hyprland
  `repeat_delay` and `repeat_rate`. A rate of zero disables repeat. Holding
  workspace-right stops before `+` when wrapping is off. With wrapping on,
  direct workspace switching cycles through existing workspaces only.
- Direct workspace-switching keys are unbound by default; configure
  `keys_tape_left` / `keys_tape_right` if you want shortcuts that cycle the tape
  and switch immediately. On the `+` placeholder they create a workspace.
- `1`–`9` (top row or keypad) switch directly to that numbered workspace and
  close the overview, creating the workspace if needed. In filter mode numbers
  type into the search box instead.
- `Return`/`space`/`g`/`f` focus the selected window; `b` brings it to the
  current workspace; `Shift+b` replaces the initial window.
- The default overview starts in navigation mode. Unbound typing is ignored;
  unbound Alt/Super shortcuts and modifier keys pass through to Hyprland.
  `/` enters/leaves filter mode. Type to filter and use `Backspace` to edit;
  bind `keys_filter_clear` if you want a clear-query shortcut. Arrow keys
  navigate the results; plain WASD types text. No built-in Ctrl shortcuts are
  bound by default. The filter strip stays reserved, so opening or closing
  search never moves window tiles. `Esc` exits filter mode and clears the
  query; press `Esc` again in navigation mode to close the overview.
  In the embedded textbox, click to place the caret, use `Home`/`End` to move
  it, or use `Shift+Left`/`Shift+Right` to select text. `Delete` removes the
  next character. Each monitor keeps its own query while filter mode remains
  active.
- `Esc` exits filter mode, then closes the overview from navigation mode; `q`
  closes in navigation mode.

### Touchpad only

- Swipes go to Hyprland by default. Set `gesture_open = 1` to open the
  overview with a three-finger swipe up. This reserves **all directions**
  for `gesture_open_fingers` fingers, including horizontal workspace swipes.
  `gesture_open_distance` sets the upward threshold.
- Two-finger scrolling or the mouse wheel anywhere in the overview pans the
  tape without switching workspaces. Keyboard or swipe selection
  recenters it.
- With `gesture_open = 1`, a two/three-finger swipe along the tape moves the workspace tape
  selection and switches workspace. Swiping to another workspace makes that
  workspace the active selection.
- Tap a window tile to focus it; tap a workspace tile to switch workspace;
  tap-and-drag a window tile onto a workspace tile to move the window there;
  tap the `+` placeholder to create a workspace.
- Right click or two-finger tap can close via normal pointer click handling.

To keep horizontal workspace swipes, leave `gesture_open = 0` and let
Hyprland match just the upward gesture in `hyprland.lua`:

```lua
hl.gesture({
  fingers = 3,
  direction = "up",
  action = function() hl.plugin.hyproverview.overview("open") end,
})
```

### Touchscreen only

- Tap a window tile to focus it; tap a workspace tile to switch workspace.
- Touch-and-drag a window tile onto a workspace tile to move the window there.
- Drag along the workspace tape to pan it.
- Tap the `+` placeholder to create and switch to a new numbered workspace.
- Tap empty space to close; touch cancellation cleanly cancels a pending drag.

### Mixed input

Mouse, touchpad, touchscreen, and keyboard can be interleaved. Pointer and touch
routes are consumed while the overview is open, touch events track their own
contact state without disturbing mouse hover, and keyboard navigation continues
to work while a pointer/touch drag is in progress. Right click always closes;
`Esc`/close keys always work.

## Configuration

All settings live under `plugin.hyproverview` (Lua) / `plugin:hyproverview:*`.
The [settings registry](src/settings.hpp) lists every default. Check a live value
with `hyprctl getoption plugin:hyproverview:window_order`.

### Scope, ordering and opening selection

| `monitor_scope` | Where the overview opens | Windows and workspaces shown |
| --- | --- | --- |
| `"current"` | Focused monitor | Local windows and workspaces |
| `"per-monitor"` | Every active, non-mirrored monitor | Each view shows only its monitor's windows in the grid, but the workspace tape shows workspaces from all monitors |
| `"all"` (default) | Focused monitor | Combined grid and tape with workspaces from all monitors |
| `"all-monitors"` | Every active, non-mirrored monitor | Every view shows the combined grid and tape from all monitors |

In `"per-monitor"` and `"all-monitors"` modes, move the pointer to choose which
monitor receives keyboard input. Each view keeps its own grid, search and
selection, while its workspace tape lists every workspace across all monitors;
selecting or dropping on a workspace tile can target any monitor. In
`"per-monitor"` mode each grid shows only its monitor's windows; in
`"all-monitors"` mode every grid shows windows from every monitor. Drag to a
workspace or `+` on the source monitor; releasing the pointer on another monitor
cancels the drag. Accepting a selection or closing dismisses all views together.
`other-workspaces` excludes each view's current workspace from its grid.
Set `tape_monitor_label = "name"` to label workspaces with output names such as
`DP-1 : 2` when multiple monitors' workspaces are shown, or `"number"` for
compact 1-based labels such as `M1 : 1` for workspace 1 on monitor 1. Default
`"off"` hides monitor labels.

Set `tape_position` to `"top"` (default), `"bottom"`, `"left"` or `"right"`.
`"up"` and `"down"` are aliases for top and bottom. `tape_height` sets the
thickness in logical pixels (width for side tapes). Each monitor sizes its
grid independently, reserving at least half for windows. Thumbnails keep
their source aspect ratio, including portrait displays. Monitor labels are
hidden by default; `tape_monitor_label = "name"` or `"number"` shows them on
workspace tiles when multiple monitors are shown (`all`, `per-monitor` or
`all-monitors`).
Names move below the workspace label on narrow tiles; numeric labels stay in
`M<monitor> : <workspace>` form.

`move_to_overview_monitor` defaults to `1`, moving the accepted workspace — or
the workspace containing the accepted window — to the monitor where the
overview opened before switching to or focusing it. This also applies to
special workspaces. Set it to `0` to leave the workspace on its original
monitor.

| `window_order` | Tile order | `initial_selection = "auto"` |
| --- | --- | --- |
| `natural` | Hyprland window list | Under the pointer, otherwise first |
| `app` or `application` | First-seen application groups, stable within each group | Under the pointer, otherwise first |
| `workspace` | Tape order: numbered workspaces first, then names; preserves order within each workspace | Under the pointer, otherwise first |
| `mru` (default) | Most recently focused first, across workspaces and monitors | Previous eligible window |

MRU takes a snapshot of Hyprland's focus history when the overview opens.
Focus changes and filtering don't reshuffle the remaining windows. New windows
are appended. Reopening takes a fresh snapshot. The grid follows this order
left-to-right on the first row, right-to-left on the second, and so on.

`initial_selection` defaults to `first`. Set it to `pointer`, `auto`, `current`
or `previous`. `previous` skips the window focused when opening. If the
requested window isn't available, the first preview is selected. For example,
with `mru` and `auto`, opening and pressing Return switches to the previous
window.

### Navigation and keyboard bindings

`navigation_wrap = 0` stops at the edges. Set it to `1` to wrap left/right
within each grid row and up/down between the first and last rows. Short rows
use the nearest available tile. On the tape, Tab then Left/Right cycles through
all tiles including `+`. Direct workspace switching skips `+` when wrapping
so a held key can't create new workspaces.

Use comma-separated `keys_*` settings or override individual sets with
`configure`. Lua overrides take precedence. An empty array unbinds a set.
Modifiers (`ctrl`, `shift`, `alt`, `super`) match exactly. Keep the global
overview shortcut in `hl.bind`; these bindings apply inside the overview.

```lua
if hl.plugin.hyproverview then
    hl.plugin.hyproverview.configure({ keys = {
        toggle_focus = { "tab", "shift+tab" },
        filter_clear = { "ctrl+u" },
        tape_left = { "ctrl+left" },
        tape_right = { "ctrl+right" },
        default_action = { "return", "space" },
    } })
end
```

| Key set (omit `keys_` in `configure`) | Default |
| --- | --- |
| `keys_left`, `keys_right` | `a,h,left` / `d,l,right` |
| `keys_up`, `keys_down` | `w,k,up` / `s,j,down` |
| `keys_toggle_focus` | `tab,shift+tab` (also in filter mode) |
| `keys_tape_left`, `keys_tape_right` | Unbound by default |
| `keys_default_action` | Falls back to `keys_go`: `return,enter,space,g,f` |
| `keys_bring`, `keys_bring_replace` | `b,shift+return,shift+space` / `shift+b` |
| `keys_close`, `keys_filter_toggle` | `escape,q` / `/` |
| `keys_filter_close` | `escape` (exits filter mode) |
| `keys_filter_bring`, `keys_filter_bring_replace` | Unbound by default |
| `keys_filter_clear` | Unbound by default |
| `keys_filter_left`, `keys_filter_right` | `left,super+a` / `right,super+d` |
| `keys_filter_up`, `keys_filter_down` | `up,super+w` / `down,super+s` |

Filter editing uses Backspace/Delete. Repeat timing comes from Hyprland's
keyboard settings. All of these remain configurable; the example above
re-enables optional Ctrl shortcuts.

### Appearance and interaction

- `gap_size`, `margin`, `background`, `background_blur`, `max_windows`
- `border_col`, `hover_border_col`, `border_size`
- `tape_position`, `tape_gap`, `tape_margin`, `tape_height`, `tape_background`, `tape_border_col`,
  `tape_active_border_col`, `tape_active_background`, `tape_drop_border_col`,
  `tape_drop_background`, `tape_placeholder_col`, `tape_text_color`,
  `tape_text_size`
- `show_new_workspace`, `tape_show_specials`, `tape_monitor_label`,
  `tape_live_previews`, `drag_threshold`
- `gesture_open`, `gesture_open_fingers`, `gesture_open_distance` (set
  `gesture_open = 0` to leave touchpad swipes to Hyprland `hl.gesture`
  callbacks that use `hl.plugin.hyproverview.navigate`)
- `show_window_text`, `window_text_font`, `window_text_size`,
  `window_text_color`, `window_text_backplate_col`, `window_text_padding`
- `animation_in_ms`, `animation_out_ms`, `animation_scale`

| `animation` | Opening and closing behavior |
| --- | --- |
| `none` | Immediate, ignoring durations |
| `fade` | Fade without moving previews |
| `fade_scale` | Fade and scale around each tile's center using `animation_scale` |
| `workspace_zoom` (default) | Local windows move between their desktop positions and grid tiles. Other windows travel from their workspace thumbnails or the nearest tape edge. |

`animation_in_ms` defaults to `250` and `animation_out_ms` defaults to `180`.

Example:

```lua
hl.config({
    plugin = {
        hyproverview = {
            window_order = "mru",
            initial_selection = "auto",
            monitor_scope = "per-monitor",
            tape_position = "left",
            navigation_wrap = 1,
            animation = "workspace_zoom",
            gap_size = 20,
            margin = 40,
            tape_height = 120,
            show_new_workspace = 1,
        },
    },
})
```

## Notes

Cross-workspace dragging intentionally moves windows at workspace level and lets
each layout decide placement. It does not map the pointer into scrolling/monocle
layout geometry. Live workspace thumbnails are enabled by default; schematic low-GPU mode is
available with `tape_live_previews = 0`. Caching thumbnails in offscreen
framebuffers is a later optimization described in `PLAN.md`.
