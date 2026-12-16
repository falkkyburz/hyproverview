# hyproverview

`hyproverview` is an experimental Hyprland plugin providing a combined overview:

- a horizontal workspace tape along the top with live workspace application thumbnails
  (or a low-GPU schematic fallback via `tape_live_previews = 0`)
- a `hyprwinview`-style grid of all windows below it (live window textures rendered on demand)
- type-to-filter, keyboard navigation, focus and bring-to-current-workspace
- dragging a window tile onto a workspace tape tile moves the window to that
  workspace at workspace granularity, independent of the target layout
- the workspace tape centers the whole row when it fits; otherwise it centers
  the selected workspace, stopping at the first and last margins
- clicking a workspace tile closes the overview and switches its owning monitor to that workspace
- clicking a window tile closes the overview, switches to that window's workspace, and focuses the window

The overview opens on the focused monitor and by default includes only that
monitor's windows and workspaces. Live thumbnails fit each source monitor's aspect ratio into
the tape. Only visible tiles are rendered. The grid displays at most `max_windows`
previews (default 64, clamped to 1-128); filtering still searches every window, and a
"Showing X of Y" prompt notes when results are truncated. The grid chooses the row and column
counts that give the largest total preview area for the current window shapes.

Workspace tape tiles render each workspace's actual application windows scaled
into the thumbnail (`tape_live_previews = 1`, default). Set
`tape_live_previews = 0` for a low-GPU schematic fallback using flat window
rectangles. The overview is event-driven once its open/close animation settles
(it does not force a refresh every frame). The overview background renders the
monitor wallpaper/background layer surfaces (e.g. hyprpaper) instead of showing
the workspace behind it; the configured `background` color is an optional
translucent dim over that wallpaper. `background_blur` defaults to `2` live
blur applications before the dim. Use `1` for a single application or `0` to
disable it. Each uses Hyprland's configured blur provider and pass count.
Border widths and corner radii are scaled by
the monitor's scale factor. Window tiles use the scaled
render hooks from `hyprwinview`. Higher-fidelity cached workspace thumbnails can
be added later behind the same UI. The plugin is based on ideas and code from the
abandoned Hyprland overview PR (#15898) and `hyprwinview`; see `licenses/`.

## Privacy and screen sharing

When sharing a monitor, everyone watching may see previews, titles and filter
text from the overview, including inactive workspaces on that monitor.
`monitor_scope = "all"` also brings in other monitors. Disabling live tape
previews does **not** hide the window grid. Share a single application or
pause sharing before opening the overview if other content is sensitive.

Session lock dismisses the overview immediately. Unlocking does not restore
the overview or its search. The plugin does not log filter text.

## Install and update with hyprpm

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
hl.bind("SUPER + SHIFT + Tab", function() hl.plugin.hyproverview.overview("toggle other-workspaces") end)
hl.bind("SUPER + Return", function() hl.plugin.hyproverview.overview("select") end)
hl.bind("SUPER + SHIFT + Return", function() hl.plugin.hyproverview.overview("bring") end)
```

`hl.plugin.hyproverview.overview(...)` accepts the same action/option strings as
the dispatcher (`toggle`, `open`, `close`, `select`, `bring`, `bring-replace`,
`toggle-filter`, `other-workspaces`, `filter`, `default-action=bring`, etc.) or
a table with `action`, `default_action`, `exclude_current_workspace`, and
`filter_mode` fields.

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
  including while filtering. On the tape, Left/Right browses without switching
  workspaces; `Return` confirms. Tab back to resume the previous window selection.
- Arrow keys / WASD move the window grid selection when the grid has focus.
- Hold a navigation key or Backspace to repeat using the keyboard's Hyprland
  `repeat_delay` and `repeat_rate`. A rate of zero disables repeat. Holding
  workspace-right stops before `+` when wrapping is off. With wrapping on,
  direct workspace switching cycles through existing workspaces only.
- `Ctrl+h` / `Ctrl+l` move the workspace tape selection and switch the monitor
  to that workspace; pressing it on the `+` placeholder creates a workspace.
- `Return`/`space`/`g`/`f` focus the selected window; `b` brings it to the
  current workspace; `Shift+b` replaces the initial window.
- `/` enters/leaves filter mode. Type to filter, use `Backspace` to edit and
  `Ctrl+u` to clear. Arrow keys navigate the results; plain WASD types text.
- `Esc` closes the overview in either mode. `q` closes in navigation mode;
  `Ctrl+g` closes in filter mode.

### Touchpad only

- **Three-finger swipe up opens the overview** (configurable via
  `gesture_open`, `gesture_open_fingers`, `gesture_open_distance`). The plugin
  consumes that swipe so it does not also trigger Hyprland's workspace swipe.
- Two-finger scrolling or the mouse wheel anywhere in the overview pans the
  tape left and right without switching workspaces. Keyboard or swipe selection
  recenters it.
- Two/three-finger horizontal swipe in the overview moves the workspace tape
  selection and switches workspace. Swiping to another workspace makes that
  workspace the active selection.
- Tap a window tile to focus it; tap a workspace tile to switch workspace;
  tap-and-drag a window tile onto a workspace tile to move the window there;
  tap the `+` placeholder to create a workspace.
- Right click or two-finger tap can close via normal pointer click handling.

### Touchscreen only

- Tap a window tile to focus it; tap a workspace tile to switch workspace.
- Touch-and-drag a window tile onto a workspace tile to move the window there.
- Drag horizontally on the workspace tape to pan it.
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

`monitor_scope = "all"` includes every monitor. `"current"` (default) restricts
both the window grid and the workspace tape to the monitor where the overview
opened. The `other-workspaces` option still excludes that monitor's current
workspace from the grid.

Set `move_to_overview_monitor = 1` to move the accepted workspace — or the
workspace containing the accepted window — to the monitor where the overview
opened before switching to or focusing it. This also applies to special
workspaces. Default `0` leaves the workspace on its original monitor; the
overview itself still renders only on the monitor where it opened.

| `window_order` | Tile order | `initial_selection = "auto"` |
| --- | --- | --- |
| `natural` (default) | Hyprland window list | Under the pointer, otherwise first |
| `app` or `application` | First-seen application groups, stable within each group | Under the pointer, otherwise first |
| `workspace` | Tape order: numbered workspaces first, then names; preserves order within each workspace | Under the pointer, otherwise first |
| `mru` | Most recently focused first, across workspaces and monitors | Previous eligible window |

MRU takes a snapshot of Hyprland's focus history when the overview opens.
Focus changes and filtering don't reshuffle the remaining windows. New windows
are appended. Reopening takes a fresh snapshot. The grid follows this order
left-to-right on the first row, right-to-left on the second, and so on.

Set `initial_selection` independently to `pointer`, `first`, `current` or
`previous`. `previous` skips the window focused when opening. If the requested
window isn't available, the first preview is selected. For example, with `mru`
and `auto`, opening and pressing Return switches to the previous window.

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
| `keys_tape_left`, `keys_tape_right` | `ctrl+h` / `ctrl+l` (switch immediately) |
| `keys_default_action` | Falls back to `keys_go`: `return,enter,space,g,f` |
| `keys_bring`, `keys_bring_replace` | `b,shift+return,shift+space` / `shift+b` |
| `keys_close`, `keys_filter_toggle` | `escape,q` / `/` |
| `keys_filter_close` | `escape,ctrl+g` |
| `keys_filter_bring`, `keys_filter_bring_replace` | `ctrl+b` / `ctrl+shift+b` |
| `keys_filter_left`, `keys_filter_right` | `left,ctrl+a,super+a` / `right,ctrl+d,super+d` |
| `keys_filter_up`, `keys_filter_down` | `up,ctrl+p,ctrl+w,super+w` / `down,ctrl+n,ctrl+s,super+s` |

Filter editing uses Backspace/Delete and Ctrl+U. Repeat timing comes from
Hyprland's keyboard settings.

### Appearance and interaction

- `gap_size`, `margin`, `background`, `background_blur`, `max_windows`
- `border_col`, `hover_border_col`, `border_size`
- `tape_gap`, `tape_margin`, `tape_height`, `tape_background`, `tape_border_col`,
  `tape_active_border_col`, `tape_active_background`, `tape_drop_border_col`,
  `tape_drop_background`, `tape_placeholder_col`, `tape_text_color`,
  `tape_text_size`
- `show_new_workspace`, `tape_show_specials`, `tape_live_previews`, `drag_threshold`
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
| `fade_scale` (default) | Fade and scale around each tile's center using `animation_scale` |
| `workspace_zoom` | Local windows move between their desktop positions and grid tiles. Other windows travel from their workspace thumbnails or the nearest tape edge. |

Example:

```lua
hl.config({
    plugin = {
        hyproverview = {
            window_order = "mru",
            initial_selection = "auto",
            monitor_scope = "current",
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
