# hyproverview implementation plan

## Goal

Build a Hyprland plugin named `hyproverview` with one combined overview mode:

- a workspace tape on any edge showing live workspace thumbnails
- a `hyprwinview`-style live window grid beside it, with filtering, keyboard navigation, focus, and bring-to-current-workspace
- dragging a window tile onto a workspace tape tile moves that window to the target workspace at workspace granularity, independent of the target layout (dwindle, master, monocle, scrolling, floating, etc.)
- clicking a workspace tile switches that monitor to the workspace

The abandoned upstream PR (#15898 `overview: add overview`) and the sibling
`~/dev/hyprwinview` plugin are the reference implementations. The local build
and `flake.lock` target Hyprland `67d56b358`. `~/dev/hyprwinview-hyprpm` contains an adapted version of
hyprwinview for those headers — prefer it for runtime API paths such as
`EventLoop::mgr()`, `Input::mgr()`, `Render::renderer()`, `Render::GL::gl()`,
`State::Workspace::state()`, and `Pointer::Cursor::overrideController()`. A copy of the PR
tree is kept at `/tmp/opencode/hyproverview-pr-ref` during development.

## Deliberate scope decisions

- No full-screen zoomed workspace canvas and no pointer transform into target
  layout geometry. That design does not generalize to scrolling/monocle.
- Workspace thumbnail previews are layout-agnostic rendered workspace scenes or
  composed window previews.
- Cross-workspace dragging is workspace-level. Placement within the target
  workspace is delegated to Hyprland/layout defaults via
  `moveWindowToWorkspace`.
- Prefer Hyprland's own services for gestures, workspace state and UI. Use its
  embedded Hyprtoolkit host for the filter below.

## Search and workspace options

Implemented from the [shared review](https://chatgpt.com/share/6b24f3ed-ac74-83ed-b247-f6df69b76215):

1. `WindowGridRuntime::searchableWindowText` indexes display names, addressable
   names and numbered IDs alongside app and title metadata. Workspace and window
   events refresh the index after moves and renames.
2. Lua `initial_query` seeds each view before the first grid layout. A nonempty
   seed enables editing unless explicitly overridden.
3. `only-current-workspace` restricts the grid before applying the preview cap,
   leaving the tape available. It conflicts with `other-workspaces`.

### Filter input

`src/ui/FilterBox.cpp` uses Hyprland's `Toolkit::host()` and Hyprtoolkit's
`CTextboxBuilder` on the compositor GL context and event loop. Only the
active view owns a textbox. Surface damage invalidates its small framebuffer;
`onTextEdited` updates the view's query. Result navigation, submit, Escape
and key repeat stay in `src/ui/input.cpp`. Switching outputs releases the
previous textbox but keeps its query until filter mode exits. Exiting filter
mode clears the query; closing the session also discards queries.
If the backend is absent the existing prompt handles text entry.

### Release checks

- In `per-monitor` mode, test a portrait screen beside a landscape screen at
  different scales. Check all four tape edges, local drops to `+`, cancellation
  on release outside the source monitor, and dismissal across both outputs.
- On two monitors, open on the higher-numbered workspace. Both active labels
  should have dots; initial tape selection should stay local. Check special
  workspaces, switching and unplugging the other monitor.
- Check grouped and monocle windows before relaxing hidden-window exclusions.
  Confirm lock dismissal and horizontal workspace gestures in a live session.
- Add a `hyprpm.toml` commit pair once a plugin commit is verified against
  a specific Hyprland release. The current target is a development snapshot.

## Architecture

### Hyprland integration boundary

- `src/overview/OverviewController.*` owns the session, input target and
  per-output views. The render pass holds a Hyprutils weak pointer to its view.
  For an in-tree port, register `Overview::CController` with Hyprland's manager
  registry, with event bus, input, renderer and session lock dependencies.
- Keep the grid, tape, drag and query algorithms in `src/core/` testable without
  a running compositor. Use Hyprland's monitor state, workspace placement and
  global window controllers for the corresponding runtime operations.
- Replace `src/main.cpp` plugin registration with native config, dispatcher and
  Lua registration. Port the pass element to `src/render/pass/`. Replace the
  hook installation and symbol lookups in `src/render/render.cpp` with direct
  renderer calls, including the direct-scanout guard and scaled clipping.
  Validate mixed-scale outputs, lock, direct scanout and damage in `hyprtester`.

### Pure core (`src/core/`, static library `hyproverview_core`)

No Hyprland headers, fully unit-testable with `ctest`.

- `core/types.hpp`, `core/strings.*` — shared geometry/string helpers.
- `core/window_grid.*` — window grid layout, serpentine visual-cell mapping,
  keyboard selection movement, hit testing, query tokenizing/matching, grouping.
- `core/workspace_tape.*` — workspace tape item list, four-edge layout with
  scrolling, selection movement, ensure-selected-visible, hit testing.
- `core/drag_drop.*` — drag threshold state and drop-target resolution between
  window tiles and workspace tape tiles.
- `core/keys.*`, `core/command.*` — key binding compilation/classification,
  consumed key/button tracking, overview command parsing (adapted from
  `hyprwinview`).

### Runtime plugin (`src/`)

- `main.cpp` — plugin lifecycle, settings registration, dispatcher and Lua
  bindings, render-stage and input event listeners.
- `settings.hpp` — plugin config values under `plugin:hyproverview:*`.
- `dispatcher.*`, `lua_api.*`, `lua_args.*` — open/close/toggle/navigate/configure
  entry points and Lua API under `hl.plugin.hyproverview.*`.
- `render/` — scaled window/workspace rendering hooks and helpers adapted from
  `hyprwinview`'s renderer integration:
  - `render_window_at_box`
  - `render_workspace_at_box`
  - render context marker pass element and function hooks
  - `labels.*` text texture cache, `text.*` cairo helpers
- `workspace_tape/runtime.*` — snapshot workspace list from Hyprland state,
  metadata, drop/move operations, thumbnail invalidation hooks, and rendering
  workspace thumbnails into tape tiles.
- `window_grid/runtime.*` — snapshot windows from Hyprland state, searchable
  metadata, ordering, previewability checks, focus/bring actions.
- `ui/overview.*`, `ui/pass_element.*` — combined overview controller:
  state, animation, rendering order, pointer/keyboard routing, filter mode,
  drag ghost/target highlight, tape click switching.

## Subagent ownership (parallel, non-overlapping files)

1. **window-grid-core** — `src/core/window_grid.*`, `tests/window_grid_test.cpp`;
   optional runtime helper `src/window_grid/*` for window snapshot/filter/order.
2. **workspace-tape-core** — `src/core/workspace_tape.*`,
   `src/core/drag_drop.*`, `tests/workspace_tape_test.cpp`,
   `tests/drag_drop_test.cpp`; optional runtime helper
   `src/workspace_tape/runtime.*` for workspace collection and move-to-workspace.
3. **render-hooks** — `src/render/**`; extract/adapt from `~/dev/hyprwinview`
   `src/workspace/render.cpp`, `src/workspace/module.cpp` hooks, and
   `src/winview_pass_element.*`; implement render helpers/hooks with a clean
   lifecycle API and active-overview callback, no dependency on legacy
   Hyprtasking code.
4. **input-keys** — `src/core/keys.*`, `src/core/command.*`,
   `tests/keys_test.cpp`, `tests/command_test.cpp`; adapted from `hyprwinview`
   key/command helpers, namespace `Hypro`, plugin name `hyproverview`.

Main agent owns scaffold, `src/main.cpp`, settings, dispatcher/Lua wiring,
`src/ui/overview.*`, integration, and final build/test verification.

## Milestones

1. Scaffold builds as a loadable Hyprland plugin (`cmake -S . -B build`).
2. Pure core modules implemented with ctest coverage.
3. Render hooks/helpers compile and are lifecycle-safe.
4. Combined overview controller renders tape + all-window grid, handles input,
   filtering, workspace switching, focus/bring, and drag-to-workspace.
5. Config/Lua/dispatcher docs, hyprpm/flake metadata, clang-format and tests pass.

## Shared interface contracts

Pure core modules live in `src/core/` and must only depend on the C++ standard
library (except `core/keys.*`, which may use `xkbcommon`). All core symbols use
`namespace Hypro`. Tests are standalone executables named `tests/<domain>_test.cpp`
with `main()`, compiled by CMake against `hyproverview_core`. Run tests in your own
build directory (for example `cmake -S . -B build-<agent> -DBUILD_TESTING=ON && cmake --build build-<agent> && ctest --test-dir build-<agent> --output-on-failure`)
so parallel agents do not race on `build/`.

### `src/core/window_grid.hpp` (owner: window-grid-core)

```cpp
namespace Hypro {
    struct SWindowGridOptions { double margin = 0.0; double gap = 0.0; };
    struct SWindowGridLayout {
        int cols = 1;
        int rows = 1;
        std::vector<SBox> tiles;
    };

    SWindowGridLayout layoutWindowGrid(const std::vector<SSize>& windowSizes,
                                       SBox area,
                                       const SWindowGridOptions& options = {});
    std::pair<int, int> windowGridVisualCell(int index, int cols);
    int windowGridIndexForVisualCell(int row, int col, int cols, int count);
    int windowGridMoveSelection(int selectedIndex, int cols, int count, int dx, int dy);
    int windowGridIndexAt(const SWindowGridLayout& layout, SPoint point);

    std::vector<std::string> queryTokens(const std::string& query);
    bool matchesQuery(const std::string& searchableLower, const std::vector<std::string>& tokens);
    std::vector<std::size_t> stableGroupOrder(const std::vector<std::string>& keys);
}
```
Layout uses the same serpentine (boustrophedon) cell ordering as `hyprwinview`.
Tiles are centered within their cell and preserve each window's aspect ratio.

### `src/core/workspace_tape.hpp` and `src/core/drag_drop.hpp` (owner: workspace-tape-core)

```cpp
namespace Hypro {
    struct SWorkspaceTapeItem {
        std::string key;
        std::string label;
        bool active = false;
        bool special = false;
        bool placeholder = false;
    };
    struct SWorkspaceTapeOptions {
        double marginX = 24.0;
        double gap = 12.0;
        double height = 96.0;
        double minTileWidth = 1.0;
        double maxTileWidth = 1e9;
    };
    struct SWorkspaceTapeLayout {
        std::vector<SBox> tiles; // monitor-local logical coordinates, scroll applied
        double tileWidth = 0.0;
        double tileHeight = 0.0;
        double contentWidth = 0.0;
        double maxScroll = 0.0;
    };

    SWorkspaceTapeLayout layoutWorkspaceTape(const std::vector<SWorkspaceTapeItem>& items,
                                             double viewportWidth, double top,
                                             double monitorAspect,
                                             const SWorkspaceTapeOptions& options = {},
                                             double scrollOffset = 0.0);
    int workspaceTapeIndexAt(const SWorkspaceTapeLayout& layout, SPoint point);
    int moveWorkspaceTapeSelection(int current, int count, int delta, bool wrap = false);
    void ensureWorkspaceTapeSelectionVisible(int selected, int count,
                                             const SWorkspaceTapeLayout& layout,
                                             double& scrollOffset);
    double clampWorkspaceTapeScroll(double scrollOffset, const SWorkspaceTapeLayout& layout);
}
```
Tape tile width is derived from `height * monitorAspect`, clamped to
`[minTileWidth, maxTileWidth]`; if a clamp changes the width, tile height is
adjusted so the preview always preserves the monitor aspect ratio (portrait
monitors get portrait tape tiles rather than stretched wide tiles). Items are laid out left to right starting at
`marginX - scrollOffset`. `maxScroll` is `max(0, contentWidth - viewportWidth)`.
Placeholders are laid out like any other item.

Drag/drop contracts:
```cpp
namespace Hypro {
    enum class EDropTargetKind { NONE, WORKSPACE, CREATE_WORKSPACE };
    struct SDropTarget {
        EDropTargetKind kind = EDropTargetKind::NONE;
        int workspaceIndex = -1;
        std::string workspaceKey;
    };

    class CDragTracker {
      public:
        void begin(int windowIndex, SPoint origin, double threshold = 6.0);
        bool update(SPoint pointer);
        void cancel();
        bool active() const;
        bool dragging() const;
        int windowIndex() const;
        SPoint origin() const;
        SDropTarget targetAt(SPoint pointer,
                             const SWorkspaceTapeLayout& tapeLayout,
                             const std::vector<SWorkspaceTapeItem>& items) const;
      private: /* ... */
    };
}
```
`update` returns true once movement from origin reaches the drag threshold.
`targetAt` returns a WORKSPACE target for a normal item, CREATE_WORKSPACE for a
placeholder, NONE outside tiles.

### `src/render/**` (owner: render-hooks)

Adapt the scaled-render plumbing from `~/dev/hyprwinview/src/workspace/render.cpp`
and the hook setup in `~/dev/hyprwinview/src/workspace/module.cpp` into a clean,
standalone module with no Hyprtasking state. Required public API in
`src/render/render.hpp`:

```cpp
void render_window_at_box(Render::CRenderContext& ctx, PHLWINDOW window, PHLMONITOR monitor,
                          const Time::steady_tp& time, CBox box, float alpha = 1.F);
void render_workspace_at_box(Render::CRenderContext& ctx, PHLMONITOR monitor,
                             PHLWORKSPACE workspace, const Time::steady_tp& time, CBox box);
bool initializeRenderHooks();
void shutdownRenderHooks();
bool overviewActiveForMonitor(PHLMONITOR monitor);
```
Use plugin handle from `src/globals.hpp` (`inline HANDLE PHANDLE`). `initializeRenderHooks`
returns false with a logged error if any required symbol hook is missing, and cleans
up hooks it already installed. Do not rely on `ht_manager` or any hyprwinview
workspace code; replace those checks with a neutral callback such as
`overviewActiveForMonitor`. Keep pass element names prefixed
`Hypro...` so unload cleanup can remove them. Also provide `src/render/text.hpp` +
`src/render/labels.hpp/.cpp` (cairo text elision/measuring and text texture cache
adapted from `~/dev/hyprwinview/src/overview/text.hpp` and `labels.*`, namespace
`Hypro`) if time allows; these files are exclusively yours.

### `src/core/keys.*` and `src/core/command.*` (owner: input-keys)

Adapt `~/dev/hyprwinview/src/overview/keys.*` and
`~/dev/hyprwinview/src/overview/command.*` into `namespace Hypro` and plugin name
`hyproverview`. Add two key sets `TAPE_LEFT` and `TAPE_RIGHT` with
`KEY_SET_NAMES` entries `"tape_left"` and `"tape_right"` (total 18 key sets) and
matching `EKeyAction::WORKSPACE_LEFT` / `WORKSPACE_RIGHT` actions, classified in
normal navigation mode (not filter mode). Update command parsing to refer to
`hyproverview:overview` in comments and keep existing actions/options.


## Current implementation status

- Core modules, tests, plugin lifecycle, settings, dispatcher, Lua API,
  render hooks, combined overview controller, and input routing compile against
  the installed Hyprland 67d56b358 headers.
- **High-fidelity workspace thumbnails are now the default:** tape tiles call
  `render_workspace_windows_at_box` with each workspace's cached window list.
  The renderer samples current geometry and live surfaces for visible tiles,
  drawing tiled windows before floating ones. `tape_live_previews = 0` keeps the
  schematic low-GPU fallback. The overview remains event-driven once settled and
  renders the monitor wallpaper background instead of the workspace behind it.
- **Input accessibility:** keyboard (grid navigation, tape navigation,
  filtering, focus/bring/close), touchpad (optional 3-finger up opens overview,
  scroll pans tape, swipe along tape moves selection, tap/drag), touchscreen
  (tap, drag-to-workspace, tape pan, cancel handling), and mixed
  input are supported. Key/live-pointer routing is event-driven; pointer drag
  and touch use separate tracking so combinations do not fight each other.
- The overview background renders monitor wallpaper/background layers via
  `render_monitor_background` before drawing the dim/tiles, so translucent
  overview elements show wallpaper rather than the workspace behind.
- Gesture-open settings: `gesture_open` (default 0), `gesture_open_fingers`
  (default 3), `gesture_open_distance` (default 60). When enabled the plugin consumes the
  matching 3-finger swipe even while closed to open the overview.

## Rendering baseline

Nested Hyprland `67d56b358`, Intel Iris Xe, 1916×1051 at 60 Hz, four animated
`weston-simple-shm` clients on one workspace. The isolated test used a local
Aquamarine build negotiating xdg-shell v5 with the headless parent. With the
debug overlay off, divide Hyprland's DRM render-engine busy time by output
surface commits over two seconds. These are approximate GPU costs for the
whole compositor, not end-to-end latency or plugin-only timings.

| Blur applications | Live tape | GPU ms/commit |
| --- | --- | ---: |
| 0 | yes | 2.37 |
| 1 | yes | 4.16 |
| 2 | yes | 5.67 |
| 1 | no | 4.09 |

The live tile changed between captures 250 ms apart. Pausing all clients
after settling yielded zero commits and zero measured GPU work in one second.
Keep one blur application as the default. Recheck with many occupied workspaces
and both outputs animating before adding framebuffer caching.

## Future fidelity steps (later, opt-in)

1. Cache workspace thumbnails in offscreen framebuffers and invalidate only on
   damage/window/workspace changes instead of nested renders per frame.
2. Add a setting to choose schematic vs cached workspace thumbnails.
3. Revisit PR workspace transition integration and richer animations only after
   the low-GPU baseline is validated.
