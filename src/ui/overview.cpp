#include "overview.hpp"
#include "pass_element.hpp"
#include "workspace_tape/runtime.hpp"
#include "window_grid/runtime.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <exception>
#include <optional>
#include <ranges>
#include <string>
#include <unordered_map>
#include <utility>

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/animation/WorkspaceAnimationController.hpp>
#include <hyprland/src/config/ConfigManager.hpp>
#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/desktop/history/WindowHistoryTracker.hpp>
#include <hyprland/src/desktop/state/FocusState.hpp>
#include <hyprland/src/desktop/state/GlobalWindowController.hpp>
#include <hyprland/src/desktop/state/WindowState.hpp>
#include <hyprland/src/desktop/view/LayerSurface.hpp>
#include <hyprland/src/desktop/view/window/Window.hpp>
#include <hyprland/src/protocols/core/Compositor.hpp>
#include <hyprland/src/event/EventBus.hpp>
#include <hyprland/src/eventLoop/EventLoopManager.hpp>
#include <hyprland/src/fullscreen/FullscreenController.hpp>
#include <hyprland/src/helpers/time/Time.hpp>
#include <hyprland/src/input/InputManager.hpp>
#include <hyprland/src/layout/LayoutManager.hpp>
#include <hyprland/src/layout/target/Target.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/pointer/PointerController.hpp>
#include <hyprland/src/pointer/PointerManager.hpp>
#include <hyprland/src/pointer/cursor/CursorShapeOverrideController.hpp>
#include <hyprland/src/render/OpenGL.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/config/shared/complex/ComplexDataTypes.hpp>
#include <hyprland/src/render/pass/BorderPassElement.hpp>
#include <hyprland/src/render/pass/RectPassElement.hpp>
#include <hyprland/src/render/pass/TexPassElement.hpp>
#include <hyprland/src/state/workspace/PlacementController.hpp>
#include <hyprland/src/state/workspace/State.hpp>
#include <hyprland/src/workspace/HLWorkspace.hpp>
#include <hyprland/protocols/wlr-layer-shell-unstable-v1.hpp>
#include <hyprland/src/seat/SeatManager.hpp>

#include <hyprland/src/helpers/Color.hpp>
#include <linux/input-event-codes.h>

#include "config_helpers.hpp"
#include "core/window_grid.hpp"
#include "render/labels.hpp"
#include "session.hpp"
#include "render/render.hpp"
#include "settings.hpp"

using namespace HyproConfig;
using Hypro::configStringOr;
using Hypro::trimmedLower;
using Hypro::WindowGridRuntime::searchableWindowText;
using Hypro::WindowGridRuntime::windowClass;
using Hypro::WindowGridRuntime::windowTitle;

namespace {
    constexpr const char* NEW_WORKSPACE_KEY     = "__hyproverview_new_workspace__";
    constexpr int         MAX_DISPLAYED_WINDOWS = 128;

    int                   displayedWindowLimit() {
        return std::clamp(static_cast<int>(*PMAXWINDOWS()), 1, MAX_DISPLAYED_WINDOWS);
    }

    Vector2D stableWindowSize(const PHLWINDOW& window) {
        if (!window)
            return {};
        auto size = window->size(Desktop::View::IGeometric::GEOMETRIC_GOAL);
        if (size.x <= 1.0 || size.y <= 1.0)
            size = window->size(Desktop::View::IGeometric::GEOMETRIC_CURRENT);
        return size;
    }

    bool previewableWindow(const PHLWINDOW& window) {
        if (!window || !window->mapped() || window->isHidden() || !window->m_workspace)
            return false;
        const auto SIZE = window->size(Desktop::View::IGeometric::GEOMETRIC_CURRENT);
        const auto animated = window->sizeAnimation()->value();
        return SIZE.x > 1 && SIZE.y > 1 && animated.x > 1 && animated.y > 1;
    }

    CHyprColor multiplyAlpha(const CHyprColor& color, double alpha) {
        return color.modifyA(static_cast<float>(color.a * std::clamp(alpha, 0.0, 1.0)));
    }

    CHyprColor opaqueOver(const CHyprColor& foreground, const CHyprColor& background) {
        const double A = std::clamp(foreground.a, 0.0, 1.0);
        return CHyprColor(static_cast<float>(foreground.r * A + background.r * (1.0 - A)),
                          static_cast<float>(foreground.g * A + background.g * (1.0 - A)),
                          static_cast<float>(foreground.b * A + background.b * (1.0 - A)), 1.F);
    }

    CBox toPixelBox(const Hypro::SBox& box, double scale) {
        return CBox{box.x * scale, box.y * scale, box.w * scale, box.h * scale};
    }

    double easeOutCubic(double t) {
        t = std::clamp(t, 0.0, 1.0);
        return 1.0 - std::pow(1.0 - t, 3.0);
    }

    double easeInCubic(double t) {
        t = std::clamp(t, 0.0, 1.0);
        return t * t * t;
    }

    bool workspaceIsSpecial(const PHLWORKSPACE& workspace) {
        return workspace && workspace->type() == Workspace::eWorkspaceType::SPECIAL;
    }

    bool workspaceBefore(const PHLWORKSPACE& lhs, const PHLWORKSPACE& rhs) {
        if (lhs == rhs)
            return false;
        const auto left  = lhs->numberedID();
        const auto right = rhs->numberedID();
        if (left && right)
            return *left < *right;
        if (left || right)
            return left.has_value();
        return lhs->addressableName() < rhs->addressableName();
    }
}

CCombinedOverview::CCombinedOverview(const PHLMONITOR&             monitor,
                                     Hypro::SWindowOverviewOptions options_) :
    pMonitor(monitor), options(std::move(options_)) {
    animationStartedAt   = Time::steadyNow();
    filterMode           = options.startInFilterMode;
    monitorScope         = Hypro::CMonitorScope(configStringOr(PMONITORSCOPE(), "current"));
    initialFocusedWindow = Desktop::focusState()->window();
    if (monitorScope.perMonitor() && monitor != Desktop::focusState()->monitor())
        initialFocusedWindow = monitor->m_activeWorkspace ?
            monitor->m_activeWorkspace->getLastFocusedWindow() :
            nullptr;
    initialFocusedWorkspace = initialFocusedWindow && initialFocusedWindow->m_workspace ?
        initialFocusedWindow->m_workspace :
        (pMonitor ? pMonitor->m_activeWorkspace : nullptr);

    windowOrder        = trimmedLower(configStringOr(PWINDOWORDER(), "natural"));
    navigationWrap     = *PNAVIGATIONWRAP() != 0;
    animationStyle     = trimmedLower(configStringOr(PANIMATION(), "fade_scale"));
    auto initial       = trimmedLower(configStringOr(PINITIALSELECTION(), "auto"));
    if (initial == "auto")
        initial = windowOrder == "mru" ? "previous" : "pointer";
    if (windowOrder == "mru" || initial == "previous") {
        // Hyprland stores focus history oldest first. Snapshot it only on open.
        if (const auto& tracker = Desktop::History::windowTracker()) {
            for (const auto& ref : tracker->fullHistory() | std::views::reverse) {
                if (const auto window = ref.lock())
                    mruOrder.remember(window->metadata().stableID());
            }
        }
    }

    collectWorkspaces();
    collectWindows();
    rebuildVisiblePreviews();

    pointerPosLocal   = Input::mgr()->getMouseCoordsInternal() - pMonitor->m_position;
    lastMousePosLocal = pointerPosLocal;
    if (initial == "previous") {
        std::vector<uint64_t> ids;
        for (const auto& entry : previews)
            ids.push_back(entry.window->metadata().stableID());
        selectedIndex = mruOrder.previous(
            ids,
            initialFocusedWindow ? std::optional{initialFocusedWindow->metadata().stableID()} :
                                   std::nullopt);
    } else if (initial == "current") {
        for (size_t i = 0; i < previews.size(); ++i) {
            if (previews[i].window == initialFocusedWindow)
                selectedIndex = static_cast<int>(i);
        }
    } else if (initial != "first" && filterQuery.empty()) {
        if (const auto index = hoveredWorkspaceIndex(); index >= 0) {
            activeSelection        = EActiveSelection::WORKSPACE;
            selectedWorkspaceIndex = index;
        } else if (const auto index = hoveredWindowIndex(); index >= 0)
            selectedIndex = index;
    }
    if (selectedIndex < 0 && !previews.empty())
        selectedIndex = 0;

    installChangeHooks();
    overlaySuspended = hasOverlaySurface();
    damage();
}

void CCombinedOverview::installChangeHooks() {
    auto refreshWindows = [this] {
        windowsDirty = true;
        damage();
    };
    auto refreshWorkspaces = [this] {
        workspacesDirty = true;
        windowsDirty    = true;
        damage();
    };
    auto& EVENTS = Event::bus()->m_events;
    windowChangeHooks.push_back(EVENTS.window.open.listen(refreshWindows));
    windowChangeHooks.push_back(EVENTS.window.close.listen(refreshWindows));
    windowChangeHooks.push_back(EVENTS.window.title.listen(refreshWindows));
    windowChangeHooks.push_back(EVENTS.window.class_.listen(refreshWindows));
    windowChangeHooks.push_back(EVENTS.window.moveToWorkspace.listen(refreshWindows));
    windowChangeHooks.push_back(EVENTS.window.active.listen(refreshWindows));
    windowChangeHooks.push_back(EVENTS.window.floating.listen(refreshWindows));
    windowChangeHooks.push_back(EVENTS.window.fullscreen.listen(refreshWindows));
    windowChangeHooks.push_back(EVENTS.window.minimize.listen([this](PHLWINDOW, bool) {
        windowsDirty = true;
        damage();
    }));
    windowChangeHooks.push_back(EVENTS.window.pin.listen(refreshWindows));
    windowChangeHooks.push_back(EVENTS.window.updateRules.listen(refreshWindows));
    windowChangeHooks.push_back(EVENTS.workspace.createdEarly.listen(refreshWorkspaces));
    windowChangeHooks.push_back(EVENTS.workspace.createdLate.listen(refreshWorkspaces));
    windowChangeHooks.push_back(EVENTS.workspace.removed.listen(refreshWorkspaces));
    windowChangeHooks.push_back(EVENTS.workspace.renamed.listen(refreshWorkspaces));
    windowChangeHooks.push_back(EVENTS.workspace.moveToMonitor.listen(refreshWorkspaces));
    windowChangeHooks.push_back(EVENTS.workspace.active.listen([this](PHLWORKSPACE workspace) {
        workspacesDirty    = true;
        windowsDirty       = true;
        const auto MONITOR = pMonitor.lock();
        if (!closing && MONITOR && workspace && workspace == MONITOR->m_activeWorkspace) {
            activeSelection           = EActiveSelection::WORKSPACE;
            pendingWorkspaceSelection = workspace;
            for (size_t i = 0; i < workspaces.size(); ++i) {
                if (workspaces[i].workspace == workspace) {
                    selectedWorkspaceIndex = static_cast<int>(i);
                    break;
                }
            }
        }
        damage();
    }));
    windowChangeHooks.push_back(
        EVENTS.workspace.specialActive.listen([this](PHLWORKSPACE, PHLMONITOR) {
            workspacesDirty = true;
            windowsDirty    = true;
            damage();
        }));
    windowChangeHooks.push_back(EVENTS.monitor.added.listen(refreshWorkspaces));
    windowChangeHooks.push_back(EVENTS.monitor.removed.listen(refreshWorkspaces));
    windowChangeHooks.push_back(EVENTS.monitor.layoutChanged.listen(refreshWorkspaces));
    windowChangeHooks.push_back(
        EVENTS.layer.opened.listen([this](PHLLS) { refreshOverlaySuspension(); }));
    windowChangeHooks.push_back(
        EVENTS.layer.closed.listen([this](PHLLS) { refreshOverlaySuspension(); }));
    windowChangeHooks.push_back(EVENTS.config.props_refreshed.listen([this](bool) {
        windowsDirty    = true;
        workspacesDirty = true;
        damage();
    }));
}

CCombinedOverview::~CCombinedOverview() {
    resetFilterBox();
    Hypro::discardQuery(filterQuery);
    if (cursorOverrideSet)
        Pointer::Cursor::overrideController()->unsetOverride(
            Pointer::Cursor::CURSOR_OVERRIDE_UNKNOWN);

    stopKeyRepeat();
    if (keyRepeatTimer && EventLoop::mgr())
        EventLoop::mgr()->removeTimer(keyRepeatTimer);
    keyRepeatTimer.reset();

    allWindows.clear();
    previews.clear();
    workspaces.clear();
    frameTiles.clear();
    tapeFrames.clear();
}

bool CCombinedOverview::inGridScope(const PHLWINDOW& window) const {
    const auto monitor = pMonitor.lock();
    return previewableWindow(window) &&
        monitorScope.includes(monitor, window->m_workspace->m_monitor.lock()) &&
        options.acceptsWorkspace(window->m_workspace == monitor->m_activeWorkspace);
}

void CCombinedOverview::collectWindows() {
    allWindows.clear();

    // Cache membership, never textures. Tape previews are independent of grid filters.
    std::unordered_map<const Workspace::CHLWorkspace*, SWorkspaceEntry*> byWorkspace;
    for (auto& entry : workspaces) {
        entry.windows.clear();
        if (entry.workspace)
            byWorkspace.emplace(entry.workspace.get(), &entry);
    }

    for (const auto& window : Desktop::windowState()->windows()) {
        if (window && window->m_workspace) {
            if (const auto it = byWorkspace.find(window->m_workspace.get());
                it != byWorkspace.end())
                it->second->windows.push_back(window);
        }
        if (!inGridScope(window))
            continue;
        allWindows.push_back({.window = window, .searchableText = searchableWindowText(window)});
    }

    const auto&              ORDER = windowOrder;
    std::vector<std::size_t> indices;
    if (ORDER == "workspace") {
        std::stable_sort(
            allWindows.begin(), allWindows.end(), [](const auto& lhs, const auto& rhs) {
                return workspaceBefore(lhs.window->m_workspace, rhs.window->m_workspace);
            });
    } else if (ORDER == "mru") {
        std::vector<uint64_t> ids;
        ids.reserve(allWindows.size());
        for (const auto& entry : allWindows)
            ids.push_back(entry.window->metadata().stableID());
        indices = mruOrder.order(ids);
    } else if (ORDER == "app" || ORDER == "application" || ORDER == "application_grouped" ||
               ORDER == "group_app" || ORDER == "group_by_app" || ORDER == "grouped_by_app") {
        std::vector<std::string> keys;
        keys.reserve(allWindows.size());
        for (size_t i = 0; i < allWindows.size(); ++i) {
            const auto& WINDOW = allWindows[i].window;
            std::string app    = WINDOW ? trimmedLower(WINDOW->metadata().appID()) : "";
            if (app.empty() && WINDOW)
                app = trimmedLower(WINDOW->metadata().initialAppID());
            keys.push_back(app.empty() ? "window:" + std::to_string(i) : "app:" + app);
        }

        indices = Hypro::stableGroupOrder(keys);
    }
    if (!indices.empty()) {
        std::vector<SWindowEntry> ordered;
        ordered.reserve(allWindows.size());
        for (const auto INDEX : indices)
            ordered.push_back(std::move(allWindows[INDEX]));
        allWindows = std::move(ordered);
    }

    windowsDirty = false;
}

void CCombinedOverview::rebuildVisiblePreviews() {
    const auto OLD_SELECTED = selectedIndex >= 0 && selectedIndex < (int)previews.size() ?
        previews[selectedIndex].window :
        PHLWINDOW{};

    const auto filterTokens = Hypro::queryTokens(filterQuery);
    const int  LIMIT        = displayedWindowLimit();
    previews.clear();
    matchedWindowCount = 0;
    for (const auto& entry : allWindows) {
        if (!Hypro::matchesQuery(entry.searchableText, filterTokens))
            continue;
        ++matchedWindowCount;
        if (previews.size() < static_cast<std::size_t>(LIMIT))
            previews.push_back(entry);
    }

    updateGridLayout();

    selectedIndex = -1;
    if (OLD_SELECTED) {
        for (size_t i = 0; i < previews.size(); ++i) {
            if (previews[i].window == OLD_SELECTED) {
                selectedIndex = static_cast<int>(i);
                break;
            }
        }
    }
    if (selectedIndex < 0 && !previews.empty())
        selectedIndex = 0;
}

void CCombinedOverview::collectWorkspaces() {
    const auto MONITOR = pMonitor.lock();
    if (!MONITOR)
        return;

    const auto OLD_KEY =
        selectedWorkspaceIndex >= 0 && selectedWorkspaceIndex < (int)workspaces.size() ?
        workspaces[selectedWorkspaceIndex].item.key :
        std::string{};

    std::vector<PHLWORKSPACE> list;
    for (PHLWORKSPACE workspace : State::Workspace::state()->workspacesCopy()) {
        if (!workspace)
            continue;
        if (!monitorScope.showsAllWorkspaces() &&
            !monitorScope.includes(MONITOR, workspace->m_monitor.lock()))
            continue;
        if (workspaceIsSpecial(workspace) && *PTAPESHOWSPECIALS() == 0)
            continue;
        list.push_back(workspace);
    }

    std::sort(list.begin(), list.end(), workspaceBefore);

    workspaces.clear();
    workspaces.reserve(list.size() + 1);
    for (const auto& workspace : list) {
        auto item = Hypro::WorkspaceTapeRuntime::workspaceTapeItem(workspace);
        workspaces.push_back({.workspace = workspace, .item = std::move(item)});
    }

    if (*PSHOWNEWWORKSPACE() != 0) {
        workspaces.push_back({
            .workspace = nullptr,
            .item =
                {
                    .key         = NEW_WORKSPACE_KEY,
                    .label       = "+",
                    .placeholder = true,
                },
        });
    }

    selectedWorkspaceIndex = -1;
    if (pendingWorkspaceSelection) {
        for (size_t i = 0; i < workspaces.size(); ++i) {
            if (workspaces[i].workspace == pendingWorkspaceSelection) {
                selectedWorkspaceIndex = static_cast<int>(i);
                break;
            }
        }
        pendingWorkspaceSelection.reset();
    } else if (!OLD_KEY.empty()) {
        for (size_t i = 0; i < workspaces.size(); ++i) {
            if (workspaces[i].item.key == OLD_KEY) {
                selectedWorkspaceIndex = static_cast<int>(i);
                break;
            }
        }
    }
    if (selectedWorkspaceIndex < 0) {
        for (size_t i = 0; i < workspaces.size(); ++i) {
            if (workspaces[i].workspace && workspaces[i].workspace == MONITOR->m_activeWorkspace) {
                selectedWorkspaceIndex = static_cast<int>(i);
                break;
            }
        }
    }
    if (selectedWorkspaceIndex < 0 && !workspaces.empty())
        selectedWorkspaceIndex = 0;

    workspacesDirty = false;
    windowsDirty    = true;
    updateTapeLayout();
    if (selectedWorkspaceIndex >= 0) {
        const double oldScroll = tapeScroll;
        Hypro::ensureWorkspaceTapeSelectionVisible(selectedWorkspaceIndex, (int)workspaces.size(),
                                                   tapeLayout, tapeScroll);
        if (tapeScroll != oldScroll)
            updateTapeLayout();
    }
}

void CCombinedOverview::updateTapeLayout() {
    const auto MONITOR = pMonitor.lock();
    if (!MONITOR)
        return;

    std::vector<Hypro::SWorkspaceTapeItem> items;
    items.reserve(workspaces.size());
    for (const auto& entry : workspaces)
        items.push_back(entry.item);

    Hypro::SWorkspaceTapeOptions tapeOptions;
    tapeOptions.marginX = std::max<double>(0.0, static_cast<double>(*PTAPEMARGIN()));
    tapeOptions.gap     = std::max<double>(0.0, static_cast<double>(*PTAPEGAP()));
    tapeOptions.height  = std::max<double>(1.0, static_cast<double>(*PTAPEHEIGHT()));

    const auto edge = Hypro::tapeEdge(configStringOr(PTAPEPOSITION(), "top"));
    tapeLayout = Hypro::layoutMonitorTape(std::move(items), {MONITOR->m_size.x, MONITOR->m_size.y},
                                          edge, tapeOptions, tapeScroll);
    tapeScroll = tapeLayout.scrollOffset;
}

void CCombinedOverview::updateGridLayout() {
    const auto MONITOR = pMonitor.lock();
    if (!MONITOR) {
        gridLayout = {};
        return;
    }

    gridSizes.resize(previews.size());
    for (size_t i = 0; i < previews.size(); ++i) {
        const auto SIZE = stableWindowSize(previews[i].window);
        gridSizes[i]    = {.w = SIZE.x, .h = SIZE.y};
    }

    Hypro::SWindowGridOptions gridOptions;
    gridOptions.margin  = std::max<double>(0.0, static_cast<double>(*PMARGIN()));
    gridOptions.gap     = std::max<double>(0.0, static_cast<double>(*PGAP()));
    auto       area     = tapeLayout.gridArea;
    const auto reserved = std::min(area.h / 3, FILTER_HEIGHT + 2 * FILTER_MARGIN);
    area.y += reserved;
    area.h -= reserved;
    gridLayout = Hypro::layoutWindowGrid(gridSizes, area, gridOptions);
}

int CCombinedOverview::hoveredWindowIndex() const {
    const auto MONITOR = pMonitor.lock();
    if (!MONITOR)
        return -1;

    const Hypro::SPoint POINT{pointerPosLocal.x, pointerPosLocal.y};
    return Hypro::windowGridIndexAt(gridLayout, POINT);
}

int CCombinedOverview::hoveredWorkspaceIndex() const {
    const auto MONITOR = pMonitor.lock();
    if (!MONITOR)
        return -1;

    const Hypro::SPoint POINT{pointerPosLocal.x, pointerPosLocal.y};
    return Hypro::workspaceTapeIndexAt(tapeLayout, POINT);
}

void CCombinedOverview::selectAt(const Vector2D& globalPos) {
    if (closing || !pMonitor)
        return;

    const auto LOCAL  = globalPos - pMonitor->m_position;
    pointerPosLocal   = LOCAL;
    lastMousePosLocal = LOCAL;

    if (const auto TAPE_INDEX = hoveredWorkspaceIndex(); TAPE_INDEX >= 0) {
        selectWorkspace(TAPE_INDEX, true);
        close(false);
        return;
    }

    const auto INDEX = hoveredWindowIndex();
    if (INDEX >= 0 && INDEX < (int)previews.size()) {
        activeSelection = EActiveSelection::WINDOW;
        selectedIndex   = INDEX;
        close(true, false, false);
        return;
    }

    close(false);
}

void CCombinedOverview::pointerPress(const Vector2D& globalPos, uint32_t button) {
    if (closing || !pMonitor)
        return;

    const auto LOCAL  = globalPos - pMonitor->m_position;
    pointerPosLocal   = LOCAL;
    lastMousePosLocal = LOCAL;
    pressedButton     = button;

    if (button == BTN_RIGHT) {
        close(false);
        return;
    }
    if (button != BTN_LEFT)
        return;
    if (filterPointer(LOCAL, true))
        return;

    if (const auto TAPE_INDEX = hoveredWorkspaceIndex(); TAPE_INDEX >= 0) {
        selectWorkspace(TAPE_INDEX, true);
        close(false);
        return;
    }

    const auto INDEX = hoveredWindowIndex();
    if (INDEX >= 0 && INDEX < (int)previews.size()) {
        activeSelection = EActiveSelection::WINDOW;
        selectedIndex   = INDEX;
        dragWindow      = previews[INDEX].window;
        drag.begin(INDEX, {LOCAL.x, LOCAL.y},
                   std::max<double>(0.0, static_cast<double>(*PDRAGTHRESHOLD())));
        damage();
        return;
    }

    close(false);
}

void CCombinedOverview::pointerRelease(const Vector2D& globalPos, uint32_t button) {
    if (closing || !pMonitor || button != BTN_LEFT)
        return;

    const auto LOCAL  = globalPos - pMonitor->m_position;
    pointerPosLocal   = LOCAL;
    lastMousePosLocal = LOCAL;

    if (filterGrab) {
        filterPointer(LOCAL, false);
        return;
    }
    if (!drag.active())
        return;

    if (!pMonitor->logicalBox().containsPoint(globalPos)) {
        drag.cancel();
        dragWindow.reset();
        dropWorkspace = -1;
        damage();
        Overview::controller().routePointer(globalPos);
        return;
    }

    if (drag.dragging()) {
        std::vector<Hypro::SWorkspaceTapeItem> items;
        items.reserve(workspaces.size());
        for (const auto& entry : workspaces)
            items.push_back(entry.item);

        const auto TARGET = drag.targetAt({LOCAL.x, LOCAL.y}, tapeLayout, items);
        applyDropTarget(TARGET);
        drag.cancel();
        dragWindow.reset();
        dropWorkspace = -1;
        damage();
        return;
    }

    const int INDEX = drag.windowIndex();
    drag.cancel();
    dragWindow.reset();
    if (INDEX >= 0 && INDEX < (int)previews.size()) {
        activeSelection = EActiveSelection::WINDOW;
        selectedIndex   = INDEX;
        close(true, false, false);
    }
}

void CCombinedOverview::pointerMove(const Vector2D& globalPos) {
    if (closing || !pMonitor || touchActive)
        return;

    const auto LOCAL  = globalPos - pMonitor->m_position;
    pointerPosLocal   = LOCAL;
    lastMousePosLocal = LOCAL;

    if (!drag.active() && filterPointer(LOCAL))
        return;
    if (drag.active()) {
        const bool MOVED = drag.update({LOCAL.x, LOCAL.y});
        if (!pMonitor->logicalBox().containsPoint(globalPos)) {
            dropWorkspace = -1;
            damage();
            return;
        }
        if (MOVED || drag.dragging()) {
            dropWorkspace = hoveredWorkspaceIndex();
            damage();
            return;
        }
    }

    if (const auto TAPE_INDEX = hoveredWorkspaceIndex(); TAPE_INDEX >= 0) {
        if (activeSelection == EActiveSelection::WORKSPACE && selectedWorkspaceIndex == TAPE_INDEX)
            return;
        activeSelection        = EActiveSelection::WORKSPACE;
        selectedWorkspaceIndex = TAPE_INDEX;
        damage();
        return;
    }

    if (const auto INDEX = hoveredWindowIndex(); INDEX >= 0 && INDEX < (int)previews.size()) {
        if (activeSelection == EActiveSelection::WINDOW && selectedIndex == INDEX)
            return;
        activeSelection = EActiveSelection::WINDOW;
        selectedIndex   = INDEX;
        damage();
    }
}

bool CCombinedOverview::handleAxis(double delta) {
    if (closing || !pMonitor)
        return false;

    // Any wheel/touchpad scroll pans the tape so touchpad-only users do not have to
    // keep the cursor over the tape.
    const double next = Hypro::clampWorkspaceTapeScroll(tapeScroll + delta, tapeLayout);
    if (next == tapeScroll)
        return true;
    tapeScroll = next;
    updateTapeLayout();
    damage();
    return true;
}

void CCombinedOverview::touchDown(const Vector2D& globalPos, int32_t touchID) {
    if (closing || !pMonitor)
        return;
    if (touchActive)
        return;

    const auto LOCAL   = globalPos - pMonitor->m_position;
    touchActive        = true;
    touchOnTape        = false;
    touchStartedOnGrid = false;
    touchScrollingTape = false;
    activeTouchID      = touchID;
    touchStartLocal    = LOCAL;
    touchStartScroll   = tapeScroll;
    pointerPosLocal    = LOCAL;
    lastMousePosLocal  = LOCAL;

    if (filterPointer(LOCAL, true))
        return;
    if (const auto TAPE_INDEX = hoveredWorkspaceIndex(); TAPE_INDEX >= 0) {
        touchOnTape            = true;
        activeSelection        = EActiveSelection::WORKSPACE;
        selectedWorkspaceIndex = TAPE_INDEX;
        damage();
        return;
    }

    const auto INDEX = hoveredWindowIndex();
    if (INDEX >= 0 && INDEX < (int)previews.size()) {
        touchStartedOnGrid = true;
        activeSelection    = EActiveSelection::WINDOW;
        selectedIndex      = INDEX;
        dragWindow         = previews[INDEX].window;
        drag.begin(INDEX, {LOCAL.x, LOCAL.y},
                   std::max<double>(0.0, static_cast<double>(*PDRAGTHRESHOLD())));
        damage();
        return;
    }

    damage();
}

void CCombinedOverview::touchMove(const Vector2D& globalPos, int32_t touchID) {
    if (!touchActive || !pMonitor || (touchID != activeTouchID && activeTouchID >= 0))
        return;

    const auto LOCAL  = globalPos - pMonitor->m_position;
    pointerPosLocal   = LOCAL;
    lastMousePosLocal = LOCAL;

    if (filterGrab) {
        filterPointer(LOCAL);
        return;
    }
    if (touchOnTape) {
        const double delta =
            tapeLayout.vertical ? LOCAL.y - touchStartLocal.y : LOCAL.x - touchStartLocal.x;
        if (touchScrollingTape ||
            std::abs(delta) > std::max<double>(4.0, static_cast<double>(*PDRAGTHRESHOLD()))) {
            touchScrollingTape = true;
            tapeScroll = Hypro::clampWorkspaceTapeScroll(touchStartScroll - delta, tapeLayout);
            updateTapeLayout();
            damage();
        }
        return;
    }

    if (drag.active()) {
        const bool MOVED = drag.update({LOCAL.x, LOCAL.y});
        if (MOVED || drag.dragging()) {
            dropWorkspace = hoveredWorkspaceIndex();
            damage();
        }
        return;
    }

    if (const auto INDEX = hoveredWindowIndex(); INDEX >= 0 && INDEX < (int)previews.size()) {
        activeSelection = EActiveSelection::WINDOW;
        selectedIndex   = INDEX;
    }
    damage();
}

void CCombinedOverview::touchUp() {
    if (!touchActive)
        return;

    const auto LOCAL              = pointerPosLocal;
    const bool WAS_ON_TAPE        = touchOnTape;
    const bool WAS_SCROLLING_TAPE = touchScrollingTape;
    const bool WAS_ON_GRID        = touchStartedOnGrid;

    touchActive        = false;
    touchOnTape        = false;
    touchStartedOnGrid = false;
    touchScrollingTape = false;
    activeTouchID      = -1;

    if (filterGrab) {
        filterPointer(LOCAL, false);
        return;
    }
    if (WAS_ON_TAPE) {
        if (!WAS_SCROLLING_TAPE) {
            const Hypro::SPoint POINT{LOCAL.x, LOCAL.y};
            const int           INDEX = Hypro::workspaceTapeIndexAt(tapeLayout, POINT);
            if (INDEX >= 0) {
                selectWorkspace(INDEX, true);
                close(false);
            }
        }
        damage();
        return;
    }

    if (drag.active()) {
        if (drag.dragging()) {
            std::vector<Hypro::SWorkspaceTapeItem> items;
            items.reserve(workspaces.size());
            for (const auto& entry : workspaces)
                items.push_back(entry.item);
            const auto TARGET = drag.targetAt({LOCAL.x, LOCAL.y}, tapeLayout, items);
            applyDropTarget(TARGET);
            drag.cancel();
            dragWindow.reset();
            dropWorkspace = -1;
            damage();
            return;
        }

        const int INDEX = drag.windowIndex();
        drag.cancel();
        dragWindow.reset();
        if (INDEX >= 0 && INDEX < (int)previews.size()) {
            activeSelection = EActiveSelection::WINDOW;
            selectedIndex   = INDEX;
            close(true, false, false);
        }
        return;
    }

    if (!WAS_ON_GRID) {
        const double DX = LOCAL.x - touchStartLocal.x;
        const double DY = LOCAL.y - touchStartLocal.y;
        if (DX * DX + DY * DY < 16.0)
            close(false);
    }
}

void CCombinedOverview::touchCancel() {
    if (touchActive && filterGrab)
        filterPointer(pointerPosLocal, false);
    if (drag.active()) {
        drag.cancel();
        dragWindow.reset();
    }
    touchActive        = false;
    touchOnTape        = false;
    touchStartedOnGrid = false;
    touchScrollingTape = false;
    activeTouchID      = -1;
    dropWorkspace      = -1;
    damage();
}

bool CCombinedOverview::swipeBegin(uint32_t fingers) {
    if (closing)
        return false;
    swipeActive  = true;
    swipeFingers = fingers;
    swipeAccum   = {};
    return true;
}

bool CCombinedOverview::swipeUpdate(uint32_t fingers, Vector2D delta) {
    if (!swipeActive)
        return false;
    swipeFingers = fingers;
    swipeAccum += delta;
    return true;
}

bool CCombinedOverview::swipeEnd(bool cancelled) {
    if (!swipeActive)
        return false;
    swipeActive = false;
    const double along  = tapeLayout.vertical ? swipeAccum.y : swipeAccum.x;
    const double across = tapeLayout.vertical ? swipeAccum.x : swipeAccum.y;
    if (!cancelled && swipeFingers >= 2 && std::abs(along) > std::abs(across) &&
        std::abs(along) >= 80.0)
        moveWorkspaceSelection(along < 0 ? 1 : -1);
    return true;
}

void CCombinedOverview::moveSelection(int dx, int dy) {
    if (previews.empty())
        return;

    const int  NEXT = Hypro::windowGridMoveSelection(selectedIndex, std::max(1, gridLayout.cols),
                                                     (int)previews.size(), dx, dy, navigationWrap);
    const bool CHANGED = activeSelection != EActiveSelection::WINDOW || NEXT != selectedIndex;
    activeSelection    = EActiveSelection::WINDOW;
    selectedIndex      = NEXT;
    if (CHANGED)
        damage();
}

void CCombinedOverview::moveWorkspaceSelection(int delta, bool switchWorkspace) {
    if (workspaces.empty())
        return;
    // Cycling through workspaces must never create one. Browsing can still
    // highlight the placeholder for an explicit Return or click.
    int count = static_cast<int>(workspaces.size());
    if (navigationWrap && switchWorkspace && workspaces.back().item.placeholder)
        --count;
    const int current = selectedWorkspaceIndex >= count ? -1 : selectedWorkspaceIndex;
    const int next    = Hypro::moveWorkspaceTapeSelection(current, count, delta, navigationWrap);
    if (next != selectedWorkspaceIndex || activeSelection != EActiveSelection::WORKSPACE)
        selectWorkspace(next, switchWorkspace);
}

void CCombinedOverview::selectWorkspace(int index, bool switchWorkspace) {
    if (index < 0 || index >= (int)workspaces.size())
        return;

    activeSelection        = EActiveSelection::WORKSPACE;
    selectedWorkspaceIndex = index;
    Hypro::ensureWorkspaceTapeSelectionVisible(index, (int)workspaces.size(), tapeLayout,
                                               tapeScroll);
    updateTapeLayout();

    if (switchWorkspace) {
        PHLWORKSPACE workspace = workspaces[index].workspace;
        if (!workspace && workspaces[index].item.placeholder)
            workspace = createWorkspaceAfterLastNumbered();
        if (workspace) {
            auto TARGET_MONITOR = workspace->m_monitor.lock();
            if (!monitorScope.showsAllWorkspaces() &&
                !monitorScope.includes(pMonitor.lock(), TARGET_MONITOR))
                return;
            if (*PMOVETOOVERVIEWMONITOR() != 0) {
                if (const auto OVERVIEW_MONITOR = pMonitor.lock()) {
                    moveWorkspaceToOverviewMonitor(workspace);
                    TARGET_MONITOR = OVERVIEW_MONITOR;
                }
            }
            if (!TARGET_MONITOR)
                TARGET_MONITOR = pMonitor.lock();
            if (TARGET_MONITOR)
                TARGET_MONITOR->changeWorkspace(workspace);
            workspacesDirty = true;
        }
    }

    damage();
}

void CCombinedOverview::moveWorkspaceToOverviewMonitor(const PHLWORKSPACE& workspace) {
    if (*PMOVETOOVERVIEWMONITOR() == 0 || !workspace)
        return;
    const auto MONITOR = pMonitor.lock();
    if (!MONITOR || workspace->m_monitor.lock() == MONITOR)
        return;
    if (State::Workspace::placementController())
        State::Workspace::placementController()->moveWorkspaceToMonitor(workspace, MONITOR, true,
                                                                        true, true);
}

void CCombinedOverview::switchToWorkspaceNumber(int number) {
    if (closing || number < 1 || number > 9 || !pMonitor)
        return;

    for (size_t i = 0; i < workspaces.size(); ++i) {
        const auto WORKSPACE = workspaces[i].workspace;
        if (!WORKSPACE)
            continue;
        if (const auto ID = WORKSPACE->numberedID(); ID && *ID == static_cast<uint32_t>(number)) {
            selectWorkspace(static_cast<int>(i), true);
            close(false);
            return;
        }
    }

    const auto   MONITOR = pMonitor.lock();
    PHLWORKSPACE workspace;
    for (PHLWORKSPACE candidate : State::Workspace::state()->workspacesCopy()) {
        if (!candidate)
            continue;
        if (const auto ID = candidate->numberedID(); ID && *ID == static_cast<uint32_t>(number)) {
            workspace = candidate;
            break;
        }
    }
    if (!workspace) {
        workspace = State::Workspace::state()->createNumbered(
            Workspace::SWorkspaceNumberedID{static_cast<uint32_t>(number)}, MONITOR);
        if (workspace)
            workspace->ready();
    }
    if (!workspace)
        return;

    auto targetMonitor = workspace->m_monitor.lock();
    if (*PMOVETOOVERVIEWMONITOR() != 0) {
        moveWorkspaceToOverviewMonitor(workspace);
        targetMonitor = MONITOR;
    }
    if (!targetMonitor)
        targetMonitor = MONITOR;
    if (targetMonitor)
        targetMonitor->changeWorkspace(workspace);
    workspacesDirty = true;
    windowsDirty    = true;
    damage();
    close(false);
}

PHLWORKSPACE CCombinedOverview::createWorkspaceAfterLastNumbered() {
    const auto MONITOR = pMonitor.lock();
    if (!MONITOR)
        return nullptr;

    uint32_t maxId = 0;
    for (PHLWORKSPACE workspace : State::Workspace::state()->workspacesCopy()) {
        if (!workspace)
            continue;
        if (const auto ID = workspace->numberedID())
            maxId = std::max(maxId, *ID);
    }

    const uint32_t NEXT_ID   = std::max<uint32_t>(1, maxId + 1);
    auto           workspace = State::Workspace::state()->createNumbered(
        Workspace::SWorkspaceNumberedID{NEXT_ID}, MONITOR);
    if (workspace)
        workspace->ready();
    return workspace;
}

void CCombinedOverview::applyDropTarget(const Hypro::SDropTarget& target) {
    if (!inGridScope(dragWindow))
        return;

    if (target.kind == Hypro::EDropTargetKind::NONE)
        return;

    PHLWORKSPACE workspace;
    if (target.kind == Hypro::EDropTargetKind::WORKSPACE) {
        if (target.workspaceIndex >= 0 && target.workspaceIndex < (int)workspaces.size())
            workspace = workspaces[target.workspaceIndex].workspace;
    } else if (target.kind == Hypro::EDropTargetKind::CREATE_WORKSPACE) {
        workspace = createWorkspaceAfterLastNumbered();
    }

    if (!workspace ||
        (!monitorScope.showsAllWorkspaces() &&
         !monitorScope.includes(pMonitor.lock(), workspace->m_monitor.lock())))
        return;

    Desktop::globalWindowController()->moveWindowToWorkspace(dragWindow, workspace);
    windowsDirty    = true;
    workspacesDirty = true;
    damage();

    // The destination workspace's thumbnail can update one loop iteration later once
    // the window presentation/workspace state has fully settled.
    const auto MONITOR = pMonitor.lock();
    if (MONITOR && EventLoop::mgr()) {
        EventLoop::mgr()->doLater([MONITOR] {
            if (Render::renderer())
                Render::renderer()->damageMonitor(MONITOR);
        });
    }
}

void CCombinedOverview::toggleFilterMode() {
    stopKeyRepeat();
    resetFilterBox();
    filterMode = !filterMode;
    if (!filterMode && !filterQuery.empty())
        setFilterQuery("");
    damage();
}

bool CCombinedOverview::deleteFilterCharacter() {
    if (filterBox) {
        const auto oldSize = filterQuery.size();
        if (editFilter(deleteKeysym, "", static_cast<uint32_t>(Input::mgr()->getModsFromAllKBs())))
            return filterQuery.size() != oldSize;
    }
    auto query = filterQuery;
    if (!Hypro::eraseLastCodepoint(query))
        return false;
    setFilterQuery(std::move(query));
    return true;
}

void CCombinedOverview::startKeyRepeat(const SP<IKeyboard>& keyboard, uint32_t keycode,
                                       Hypro::EKeyAction action) {
    if (!EventLoop::mgr() || keyboard->m_repeatRate <= 0 || !keyboard->m_xkbKeymap ||
        !xkb_keymap_key_repeats(keyboard->m_xkbKeymap, keycode + 8))
        return;

    repeatingKey      = keycode;
    repeatingKeyboard = keyboard;
    repeatingAction   = action;
    repeatingMods     = Input::mgr()->getModsFromAllKBs();
    if (!keyRepeatTimer) {
        keyRepeatTimer = makeShared<EventLoop::CEventLoopTimer>(
            std::nullopt,
            [this](const SP<EventLoop::CEventLoopTimer>& self, void*) {
                const auto kb = repeatingKeyboard.lock();
                if (!repeatingKey || closing || isSuspended() || !kb || !kb->m_enabled ||
                    kb->m_repeatRate <= 0 || !kb->getPressed(*repeatingKey) ||
                    repeatingMods != Input::mgr()->getModsFromAllKBs()) {
                    stopKeyRepeat();
                    return;
                }
                self->updateTimeout(
                    std::chrono::milliseconds(std::max(1, 1000 / kb->m_repeatRate)));
                runRepeatableAction(repeatingAction, true);
            },
            nullptr);
        EventLoop::mgr()->addTimer(keyRepeatTimer);
    }
    keyRepeatTimer->updateTimeout(std::chrono::milliseconds(std::max(1, keyboard->m_repeatDelay)));
}

void CCombinedOverview::stopKeyRepeat() {
    repeatingKey.reset();
    repeatingKeyboard.reset();
    if (keyRepeatTimer)
        keyRepeatTimer->updateTimeout(std::nullopt);
}

void CCombinedOverview::setFilterQuery(std::string query) {
    if (filterQuery == query)
        return;
    Hypro::discardQuery(filterQuery);
    filterQuery.swap(query);
    rebuildVisiblePreviews();
    damage();
}

void CCombinedOverview::activateSelection(bool bring, bool replaceInitial) {
    if (closing)
        return;

    if (activeSelection == EActiveSelection::WORKSPACE) {
        if (selectedWorkspaceIndex >= 0 && selectedWorkspaceIndex < (int)workspaces.size())
            selectWorkspace(selectedWorkspaceIndex, true);
        close(false);
        return;
    }

    close(true, bring, replaceInitial);
}

void CCombinedOverview::runDefaultSelected() {
    switch (options.defaultAction) {
        case Hypro::EDefaultAction::SELECT: activateSelection(false, false); return;
        case Hypro::EDefaultAction::BRING: activateSelection(true, false); return;
        case Hypro::EDefaultAction::BRING_REPLACE: activateSelection(true, true); return;
    }
}

void CCombinedOverview::focusWindow(const PHLWINDOW& window, bool bring, bool replaceInitial) {
    if (!window || !window->mapped() || !window->m_workspace)
        return;

    const auto FOCUSSTATE                  = Desktop::focusState();
    const auto MONITOR                     = pMonitor.lock();
    const auto TARGET_WORKSPACE            = replaceInitial && initialFocusedWorkspace ?
        initialFocusedWorkspace :
        (MONITOR ? MONITOR->m_activeWorkspace : nullptr);
    const auto SELECTED_ORIGINAL_WORKSPACE = window->m_workspace;
    const auto SELECTED_TARGET             = window->layoutTarget();
    const auto INITIAL_TARGET =
        initialFocusedWindow ? initialFocusedWindow->layoutTarget() : SP<Layout::ITarget>{};
    const bool CAN_REPLACE_INITIAL = replaceInitial && Layout::mgr() && initialFocusedWindow &&
        initialFocusedWindow != window && initialFocusedWindow->mapped() &&
        initialFocusedWindow->m_workspace && SELECTED_ORIGINAL_WORKSPACE && SELECTED_TARGET &&
        INITIAL_TARGET && !Fullscreen::controller()->isFullscreen(window) &&
        !Fullscreen::controller()->isFullscreen(initialFocusedWindow);

    if (CAN_REPLACE_INITIAL) {
        Layout::mgr()->switchTargets(SELECTED_TARGET, INITIAL_TARGET, true);
    } else if (replaceInitial && initialFocusedWindow && initialFocusedWindow != window &&
               initialFocusedWindow->mapped() && initialFocusedWindow->m_workspace &&
               SELECTED_ORIGINAL_WORKSPACE &&
               initialFocusedWindow->m_workspace != SELECTED_ORIGINAL_WORKSPACE) {
        Desktop::globalWindowController()->moveWindowToWorkspace(initialFocusedWindow,
                                                                 SELECTED_ORIGINAL_WORKSPACE);
    }

    if ((bring || replaceInitial) && TARGET_WORKSPACE && window->m_workspace != TARGET_WORKSPACE) {
        Desktop::globalWindowController()->moveWindowToWorkspace(window, TARGET_WORKSPACE);
    }

    // Clicking a window on another workspace must switch to that workspace first.
    if (window->m_workspace) {
        if (*PMOVETOOVERVIEWMONITOR() != 0) {
            moveWorkspaceToOverviewMonitor(window->m_workspace);
            if (const auto MONITOR = pMonitor.lock();
                MONITOR && MONITOR->m_activeWorkspace != window->m_workspace)
                MONITOR->changeWorkspace(window->m_workspace);
        } else {
            const auto TARGET_MONITOR = window->m_workspace->m_monitor.lock() ?
                window->m_workspace->m_monitor.lock() :
                pMonitor.lock();
            if (TARGET_MONITOR && TARGET_MONITOR->m_activeWorkspace != window->m_workspace)
                TARGET_MONITOR->changeWorkspace(window->m_workspace);
        }
    }

    FOCUSSTATE->fullWindowFocus(window, Desktop::FOCUS_REASON_KEYBIND);
    Pointer::pointerController()->warpTo(window->middle());
}

double CCombinedOverview::animationVisibleAmount() const {
    const Config::INTEGER DURATION_MS = closing ? std::max<Config::INTEGER>(0, *PANIMATIONOUTMS()) :
                                                  std::max<Config::INTEGER>(0, *PANIMATIONINMS());
    if (animationStyle == "none" || DURATION_MS <= 0)
        return closing ? 0.0 : 1.0;

    const auto ELAPSED_MS =
        std::chrono::duration<double, std::milli>(Time::steadyNow() - animationStartedAt).count();
    const double T = std::clamp(ELAPSED_MS / (double)DURATION_MS, 0.0, 1.0);
    return closing ? 1.0 - easeInCubic(T) : easeOutCubic(T);
}

bool CCombinedOverview::animationComplete() const {
    if (!closing)
        return false;
    const auto DURATION_MS = std::max<Config::INTEGER>(0, *PANIMATIONOUTMS());
    if (animationStyle == "none" || DURATION_MS <= 0)
        return true;
    const auto ELAPSED_MS =
        std::chrono::duration<double, std::milli>(Time::steadyNow() - animationStartedAt).count();
    return ELAPSED_MS >= (double)DURATION_MS;
}

void CCombinedOverview::close(bool focusSelection, bool bringSelection,
                              bool replaceInitialSelection) {
    if (closing)
        return;

    Overview::controller().beginClose();

    if (focusSelection && activeSelection == EActiveSelection::WORKSPACE) {
        if (selectedWorkspaceIndex >= 0 && selectedWorkspaceIndex < (int)workspaces.size())
            selectWorkspace(selectedWorkspaceIndex, true);
    } else if (focusSelection && selectedIndex >= 0 && selectedIndex < (int)previews.size()) {
        const auto window = previews[selectedIndex].window;
        if (inGridScope(window))
            focusWindow(window, bringSelection, replaceInitialSelection);
    }
}

void CCombinedOverview::beginClose() {
    stopKeyRepeat();
    if (cursorOverrideSet) {
        Pointer::Cursor::overrideController()->unsetOverride(
            Pointer::Cursor::CURSOR_OVERRIDE_UNKNOWN);
        cursorOverrideSet = false;
    }

    resetFilterBox();
    Hypro::discardQuery(filterQuery);
    filterMode = false;
    labels.clear();
    closing            = true;
    animationStartedAt = Time::steadyNow();
    drag.cancel();
    dragWindow.reset();
    dropWorkspace = -1;

    damage();
}

void CCombinedOverview::damage() {
    if (pMonitor && Render::renderer())
        Render::renderer()->damageMonitor(pMonitor.lock());
}

bool CCombinedOverview::backgroundBlurEnabled() const {
    return *PBACKGROUNDBLUR() > 0 && !occludesScene();
}

bool CCombinedOverview::occludesScene() const {
    return !isAnimating() && CHyprColor(static_cast<uint64_t>(*PBACKGROUND())).a >= 1.0;
}

bool CCombinedOverview::isAnimating() const {
    return closing ? !animationComplete() : animationVisibleAmount() < 1.0;
}

bool CCombinedOverview::isClosing() const {
    return closing;
}

bool CCombinedOverview::isSuspended() const {
    return overlaySuspended || !overviewSessionAllowed();
}

bool CCombinedOverview::hasOverlaySurface() const {
    const auto MONITOR = pMonitor.lock();
    if (!MONITOR)
        return false;
    for (const auto& ref : MONITOR->m_layerSurfaceLayers[ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY]) {
        const auto LAYER = ref.lock();
        if (!LAYER || !LAYER->mapped())
            continue;
        const auto SURFACE = LAYER->wlSurface();
        if (!SURFACE)
            continue;
        const auto RESOURCE = SURFACE->resource();
        // Wait until the overlay has actually committed a visible buffer, otherwise
        // suspending on the map event shows the live workspace for a frame.
        if (RESOURCE && RESOURCE->m_current.texture)
            return true;
    }
    return false;
}

bool CCombinedOverview::hasOpaqueOverlaySurface() const {
    const auto MONITOR = pMonitor.lock();
    if (!MONITOR)
        return false;
    for (const auto& ref : MONITOR->m_layerSurfaceLayers[ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY]) {
        const auto LAYER = ref.lock();
        if (!LAYER || !LAYER->mapped())
            continue;
        const auto SURFACE = LAYER->wlSurface();
        if (!SURFACE)
            continue;
        const auto RESOURCE = SURFACE->resource();
        if (!RESOURCE || !RESOURCE->m_current.texture)
            continue;
        // Hyprland fades new layer surfaces in. Keep drawing the live overview
        // underneath until the overlay is fully opaque, otherwise the workspace
        // flashes through during the fade-in.
        if (LAYER->alpha().getTotal() < 0.999F)
            continue;
        return true;
    }
    return false;
}

void CCombinedOverview::refreshOverlaySuspension() {
    const bool SUSPENDED = hasOverlaySurface();
    const bool OPAQUE    = SUSPENDED && hasOpaqueOverlaySurface();
    if (SUSPENDED == overlaySuspended && OPAQUE == overlayOpaque)
        return;

    const bool INPUT_CHANGED = SUSPENDED != overlaySuspended;
    overlaySuspended         = SUSPENDED;
    overlayOpaque            = OPAQUE;

    if (INPUT_CHANGED) {
        if (SUSPENDED) {
            stopKeyRepeat();
            resetFilterBox();
            if (cursorOverrideSet) {
                Pointer::Cursor::overrideController()->unsetOverride(
                    Pointer::Cursor::CURSOR_OVERRIDE_UNKNOWN);
                cursorOverrideSet = false;
            }
        } else if (this == Overview::controller().active().get() && !closing && pMonitor) {
            Pointer::Cursor::overrideController()->setOverride(
                "left_ptr", Pointer::Cursor::CURSOR_OVERRIDE_UNKNOWN);
            cursorOverrideSet = true;
        }
    }
    damage();
}

void CCombinedOverview::render(Render::CRenderContext& ctx) {
    if (closing && animationComplete()) {
        Overview::controller().reset();
        return;
    }

    refreshOverlaySuspension();
    if (overlayOpaque)
        return;
    if (overlaySuspended) {
        // Overlay is still fading in: keep driving the live overview on top of it
        // until it becomes opaque, then hand the screen over to the overlay.
        damage();
    }

    const auto MONITOR = pMonitor.lock();
    if (!MONITOR)
        return;

    if (!closing) {
        if (workspacesDirty)
            collectWorkspaces();
        if (windowsDirty) {
            collectWindows();
            rebuildVisiblePreviews();
        } else {
            // Layout animations and resizes can change goals without changing membership.
            for (size_t i = 0; i < previews.size(); ++i) {
                const auto size = stableWindowSize(previews[i].window);
                if (size.x != gridSizes[i].w || size.y != gridSizes[i].h) {
                    updateGridLayout();
                    break;
                }
            }
        }
    }

    const double SCALE      = MONITOR->m_scale;
    const double VISIBLE    = animationVisibleAmount();
    const int    BORDER     = static_cast<int>(std::max<Config::INTEGER>(0, *PBORDERSIZE()));
    const double BASE_SCALE = std::clamp<double>(*PANIMATIONSCALE(), 0.01, 1.0);
    const bool   zoom       = animationStyle == "workspace_zoom" && VISIBLE < 1.0;
    std::unordered_map<const Workspace::CHLWorkspace*, Hypro::SBox> zoomViewports;
    if (zoom) {
        // Other workspaces emerge from their thumbnails. Limit off-screen
        // origins to the nearest edge even when the tape is very long.
        for (size_t i = 0; i < workspaces.size() && i < tapeLayout.tiles.size(); ++i) {
            if (!workspaces[i].workspace)
                continue;
            auto viewport = tapeLayout.tiles[i];
            viewport.x    = std::clamp(viewport.x, -viewport.w, MONITOR->m_size.x);
            viewport.y    = std::clamp(viewport.y, -viewport.h, MONITOR->m_size.y);
            zoomViewports.emplace(workspaces[i].workspace.get(), viewport);
        }
    }

    frameTiles.clear();
    frameTiles.reserve(previews.size());
    const bool inputActive = this == Overview::controller().active().get();
    // A workspace can move between collecting previews and drawing a frame.
    for (size_t i = 0; i < previews.size() && i < gridLayout.tiles.size(); ++i) {
        if (!inGridScope(previews[i].window))
            continue;
        auto  box   = gridLayout.tiles[i];
        float alpha = static_cast<float>(VISIBLE);
        if (zoom) {
            const auto& window = previews[i].window;
            const auto& ws     = window->m_workspace;
            const auto  source = ws->m_monitor.lock();
            const bool  local =
                ws == MONITOR->m_activeWorkspace || ws == MONITOR->m_activeSpecialWorkspace;
            const auto it = zoomViewports.find(ws.get());
            if (source && (local || it != zoomViewports.end())) {
                const auto viewport =
                    local ? Hypro::SBox{0, 0, MONITOR->m_size.x, MONITOR->m_size.y} : it->second;
                const auto geometry =
                    window->geometricBox(Desktop::View::IGeometric::GEOMETRIC_GOAL);
                box = Hypro::workspaceZoomBox(box, {geometry.x, geometry.y, geometry.w, geometry.h},
                                              {source->m_position.x, source->m_position.y,
                                               source->m_size.x, source->m_size.y},
                                              viewport, VISIBLE);
                if (local)
                    alpha = 1.F;
            }
        } else if (animationStyle == "fade_scale")
            box = box.scaledAroundCenter(std::lerp(BASE_SCALE, 1.0, VISIBLE));
        CBox px = toPixelBox(box, SCALE).round();
        if (px.empty())
            continue;
        const bool SELECTED =
            inputActive && activeSelection == EActiveSelection::WINDOW && (int)i == selectedIndex;
        frameTiles.push_back({previews[i].window, px, alpha, SELECTED});
    }

    tapeFrames.clear();
    tapeFrames.reserve(tapeLayout.tiles.size());
    for (size_t i = 0; i < tapeLayout.tiles.size() && i < workspaces.size(); ++i) {
        const auto& workspace = workspaces[i].workspace;
        if (!workspaces[i].item.placeholder &&
            (!workspace ||
             (!monitorScope.showsAllWorkspaces() &&
              !monitorScope.includes(MONITOR, workspace->m_monitor.lock()))))
            continue;
        auto box = tapeLayout.tiles[i];
        if (box.x + box.w + BORDER <= 0 || box.x - BORDER >= MONITOR->m_size.x ||
            box.y + box.h + BORDER <= 0 || box.y - BORDER >= MONITOR->m_size.y)
            continue;
        CBox       px = toPixelBox(box, SCALE).round();
        const bool SELECTED = inputActive && activeSelection == EActiveSelection::WORKSPACE &&
            (int)i == selectedWorkspaceIndex;
        const bool DROP = (int)i == dropWorkspace;
        tapeFrames.push_back({i, px, SELECTED, DROP, workspaces[i].item.placeholder});
    }

    const auto NOW = Time::steadyNow();

    // Cover the live workspace with the monitor wallpaper/background layers so
    // the overview never shows the workspace behind it through translucent parts.
    if (!occludesScene())
        render_monitor_background(ctx, MONITOR, NOW, nullptr);

    Render::IHyprRenderer::addPassElement(ctx, makeUnique<CHyproPassElement>(m_self, false));

    if (*PTAPELIVEPREVIEWS() != 0) {
        // Higher-fidelity workspace thumbnails: render each workspace's actual
        // windows (no activation, wallpaper clear, or shell layers) scaled into
        // its tape tile. The settled overview stays event-driven.
        for (const auto& tapeFrame : tapeFrames) {
            if (tapeFrame.placeholder || tapeFrame.index >= workspaces.size())
                continue;
            const auto WORKSPACE = workspaces[tapeFrame.index].workspace;
            if (WORKSPACE)
                render_workspace_windows_at_box(ctx, MONITOR, WORKSPACE, NOW, tapeFrame.boxPx,
                                                static_cast<float>(VISIBLE),
                                                workspaces[tapeFrame.index].windows);
        }
    }

    for (const auto& tile : frameTiles) {
        if (!tile.window)
            continue;
        CBox globalLogical = tile.tilePx.copy().scale(1.0 / SCALE);
        globalLogical      = globalLogical.translate(MONITOR->m_position);
        render_window_at_box(ctx, tile.window, MONITOR, NOW, globalLogical, tile.alpha);
    }

    if (drag.dragging() && inGridScope(dragWindow) &&
        MONITOR->logicalBox().containsPoint(pointerPosLocal + MONITOR->m_position)) {
        const auto   WIN_SIZE = stableWindowSize(dragWindow);
        const double W = std::min(MONITOR->m_size.x * 0.24, std::max(120.0, WIN_SIZE.x * 0.5));
        const double H = W * std::max(0.1, WIN_SIZE.y / std::max(1.0, WIN_SIZE.x));
        CBox         ghostLocal{pointerPosLocal.x - W / 2.0, pointerPosLocal.y - H / 2.0, W, H};
        CBox         ghostGlobal = CBox{ghostLocal.pos() + MONITOR->m_position, ghostLocal.size()};
        render_window_at_box(ctx, dragWindow, MONITOR, NOW, ghostGlobal, 0.85F);
    }

    if (BORDER > 0) {
        const int INNER_ROUND = std::max(
            2, static_cast<int>(std::round(std::min(2.0 * BORDER, 10.0) * MONITOR->m_scale)));
        const auto ADD_BORDER = [&](const CBox& box, const CHyprColor& color) {
            CBorderPassElement::SBorderData border;
            border.box        = box;
            border.grad1      = Config::CGradientValueData(color);
            border.borderSize = BORDER;
            border.round      = INNER_ROUND;
            border.a          = 1.F;
            Render::IHyprRenderer::addPassElement(ctx, makeUnique<CBorderPassElement>(border));
        };

        // Composite configured (possibly translucent) borders over the tile backing so
        // the border ring is opaque and masks square content corners completely.
        const auto TAPE_BACKING   = CHyprColor(static_cast<uint64_t>(*PTAPEBACKGROUND()));
        const auto TAPE_ACTIVE_BK = CHyprColor(static_cast<uint64_t>(*PTAPEACTIVEBG()));
        const auto TAPE_DROP_BK   = CHyprColor(static_cast<uint64_t>(*PTAPEDROPBG()));
        const auto TAPE_NORMAL =
            opaqueOver(CHyprColor(static_cast<uint64_t>(*PTAPEBORDER())), TAPE_BACKING);
        const auto TAPE_ACTIVE =
            opaqueOver(CHyprColor(static_cast<uint64_t>(*PTAPEACTIVEBORDER())), TAPE_ACTIVE_BK);
        const auto TAPE_DROP =
            opaqueOver(CHyprColor(static_cast<uint64_t>(*PTAPEDROPBORDER())), TAPE_DROP_BK);
        for (const auto& tape : tapeFrames) {
            const auto& COLOR = tape.dropTarget ? TAPE_DROP :
                tape.selected                   ? TAPE_ACTIVE :
                                                  TAPE_NORMAL;
            ADD_BORDER(tape.boxPx, multiplyAlpha(COLOR, VISIBLE));
        }

        const auto GRID_BACKING = CHyprColor(static_cast<uint64_t>(*PBACKGROUND()));
        const auto GRID_NORMAL =
            opaqueOver(CHyprColor(static_cast<uint64_t>(*PBORDER())), GRID_BACKING);
        const auto GRID_HOVER =
            opaqueOver(CHyprColor(static_cast<uint64_t>(*PHOVERBORDER())), GRID_BACKING);
        for (const auto& tile : frameTiles)
            ADD_BORDER(tile.tilePx,
                       multiplyAlpha(tile.selected ? GRID_HOVER : GRID_NORMAL, VISIBLE));
    }

    Render::IHyprRenderer::addPassElement(ctx, makeUnique<CHyproPassElement>(m_self, true));

    if (Render::renderer()->shouldRenderCursor())
        Pointer::mgr()->renderSoftwareCursorsFor(ctx, pMonitor.lock(), Time::steadyNow(),
                                                 ctx.m_data.damage);

    // Only drive frames while opening/closing. Once settled, the overview is
    // event-driven so it does not burn GPU composing previews every refresh.
    if (isAnimating())
        damage();
}

void CCombinedOverview::drawBackground(Render::CRenderContext& ctx) {
    const auto MONITOR = pMonitor.lock();
    if (!MONITOR)
        return;

    const double VISIBLE     = animationVisibleAmount();
    CRegion      FULL_DAMAGE = {0, 0, INT16_MAX, INT16_MAX};
    const auto   BG          = CHyprColor(static_cast<uint64_t>(*PBACKGROUND()));
    const CBox   screen{{0, 0}, MONITOR->m_transformedSize};
    const bool   blur = backgroundBlurEnabled() && VISIBLE > 0;
    // Each live blur samples the current framebuffer. Apply the tint only once.
    if (blur && *PBACKGROUNDBLUR() >= 2)
        Render::GL::gl()->renderRect(
            ctx, screen, CHyprColor(0.F, 0.F, 0.F, 0.F),
            {.damage = &FULL_DAMAGE, .blur = true, .blurA = (float)VISIBLE});
    Render::GL::gl()->renderRect(ctx, screen, multiplyAlpha(BG, VISIBLE),
                                 {.damage = &FULL_DAMAGE, .blur = blur, .blurA = (float)VISIBLE});

    const int  BORDER = static_cast<int>(std::max<Config::INTEGER>(0, *PBORDERSIZE()));

    const int  TAPE_BORDER         = BORDER;
    const auto TAPE_BG             = CHyprColor(static_cast<uint64_t>(*PTAPEBACKGROUND()));
    const auto TAPE_ACTIVE_BG      = CHyprColor(static_cast<uint64_t>(*PTAPEACTIVEBG()));
    const auto TAPE_PLACEHOLDER_BG = CHyprColor(static_cast<uint64_t>(*PTAPEPLACEHOLDER()));
    const auto TAPE_DROP_BG        = CHyprColor(static_cast<uint64_t>(*PTAPEDROPBG()));

    for (const auto& tape : tapeFrames) {
        const auto&  COLOR_BG      = tape.dropTarget ? TAPE_DROP_BG :
            tape.selected                            ? TAPE_ACTIVE_BG :
            tape.placeholder                         ? TAPE_PLACEHOLDER_BG :
                                                       TAPE_BG;
        const double ROUND_LOGICAL = TAPE_BORDER > 0 ? std::min(10.0, 2.0 * TAPE_BORDER) : 10.0;
        const int    ROUND =
            std::max(2, static_cast<int>(std::round(ROUND_LOGICAL * MONITOR->m_scale)));
        Render::GL::gl()->renderRect(ctx, tape.boxPx, multiplyAlpha(COLOR_BG, VISIBLE),
                                     {.damage = &FULL_DAMAGE, .round = ROUND});

        if (*PTAPELIVEPREVIEWS() != 0 || tape.placeholder || tape.index >= workspaces.size())
            continue;

        const auto WORKSPACE = workspaces[tape.index].workspace;
        if (!WORKSPACE)
            continue;
        const auto SOURCE_MONITOR = WORKSPACE->m_monitor.lock();
        if (!SOURCE_MONITOR || SOURCE_MONITOR->m_size.x <= 1.0 || SOURCE_MONITOR->m_size.y <= 1.0)
            continue;

        // Schematic miniature: flat rectangles for the workspace's windows in its
        // monitor viewport. Cheap, layout-agnostic, and avoids nested scene renders.
        const double PAD   = std::max(1.0, 2.0 * MONITOR->m_scale);
        const CBox   INNER = tape.boxPx.copy().expand(-PAD);
        if (INNER.w <= 1.0 || INNER.h <= 1.0)
            continue;

        for (const auto& window : workspaces[tape.index].windows) {
            if (!window || !window->mapped() || window->isHidden() ||
                window->m_workspace != WORKSPACE)
                continue;

            const CBox   WB = window->getWindowMainSurfaceBox();
            const double NX = (WB.x - SOURCE_MONITOR->m_position.x) / SOURCE_MONITOR->m_size.x;
            const double NY = (WB.y - SOURCE_MONITOR->m_position.y) / SOURCE_MONITOR->m_size.y;
            const double NW = WB.w / SOURCE_MONITOR->m_size.x;
            const double NH = WB.h / SOURCE_MONITOR->m_size.y;
            const double X1 = std::clamp(NX, 0.0, 1.0);
            const double Y1 = std::clamp(NY, 0.0, 1.0);
            const double X2 = std::clamp(NX + NW, 0.0, 1.0);
            const double Y2 = std::clamp(NY + NH, 0.0, 1.0);
            if (X2 - X1 <= 0.001 || Y2 - Y1 <= 0.001)
                continue;

            const CBox WINDOW_BOX{
                INNER.x + X1 * INNER.w,
                INNER.y + Y1 * INNER.h,
                (X2 - X1) * INNER.w,
                (Y2 - Y1) * INNER.h,
            };
            const auto SCHEMATIC_COLOR =
                CHyprColor(0.72F, 0.76F, 0.86F, static_cast<float>(0.38 * VISIBLE));
            Render::GL::gl()->renderRect(
                ctx, WINDOW_BOX, SCHEMATIC_COLOR,
                {.damage = &FULL_DAMAGE,
                 .round  = static_cast<float>(std::max(1.0, 2.0 * MONITOR->m_scale))});
        }
    }
}

void CCombinedOverview::drawForeground(Render::CRenderContext& ctx) {
    const auto MONITOR = pMonitor.lock();
    if (!MONITOR)
        return;

    const double SCALE       = MONITOR->m_scale;
    const double VISIBLE     = animationVisibleAmount();
    CRegion      FULL_DAMAGE = {0, 0, INT16_MAX, INT16_MAX};

    const bool   SHOW_TEXT      = *PSHOWWINDOWTEXT() != 0;
    const bool   SHOW_FILTER    = filterMode || !filterQuery.empty();
    const bool   TRUNCATED      = previews.size() < matchedWindowCount;
    const bool   SHOW_PROMPT    = SHOW_FILTER || TRUNCATED;
    const auto   TEXT_COLOR     = CHyprColor(static_cast<uint64_t>(*PWINDOWTEXTCOLOR()));
    const auto   TEXT_BACKPLATE = CHyprColor(static_cast<uint64_t>(*PWINDOWTEXTBACKPLATE()));
    const int    TEXT_SIZE = static_cast<int>(std::max<Config::INTEGER>(1, *PWINDOWTEXTSIZE()));
    const int    TEXT_PADDING =
        std::max(0, static_cast<int>(std::round(*PWINDOWTEXTPADDING() * SCALE)));
    const int  TEXT_FONT_SIZE = std::max(1, static_cast<int>(std::round(TEXT_SIZE * SCALE)));
    const auto TEXT_FONT =
        SHOW_TEXT || SHOW_PROMPT ? configStringOr(PWINDOWTEXTFONT(), "Sans") : std::string{};

    labels.beginFrame();

    if (SHOW_TEXT) {
        for (const auto& tile : frameTiles) {
            if (tile.tilePx.w <= TEXT_PADDING * 2 + TEXT_FONT_SIZE ||
                tile.tilePx.h <= TEXT_PADDING * 2 + TEXT_FONT_SIZE)
                continue;
            const int MAX_WIDTH =
                std::max(1, static_cast<int>(std::round(tile.tilePx.w - TEXT_PADDING * 2)));
            std::vector<std::string> lines;
            const auto               TITLE = windowTitle(tile.window);
            const auto               CLASS = windowClass(tile.window);
            if (!TITLE.empty())
                lines.push_back(TITLE);
            if (!CLASS.empty() && CLASS != TITLE)
                lines.push_back(CLASS);
            if (lines.empty())
                continue;

            const auto TEXT =
                labels.textureForLines(lines, TEXT_FONT_SIZE, MAX_WIDTH, TEXT_COLOR, TEXT_FONT);
            if (!TEXT.texture)
                continue;
            const double LABEL_SCALE =
                std::min({1.0, (tile.tilePx.w - TEXT_PADDING * 2) / TEXT.size.x,
                          (tile.tilePx.h - TEXT_PADDING * 2) / TEXT.size.y});
            const double W = TEXT.size.x * LABEL_SCALE;
            const double H = TEXT.size.y * LABEL_SCALE;
            CBox         labelBox{tile.tilePx.x + TEXT_PADDING,
                                  std::max(tile.tilePx.y + TEXT_PADDING,
                                           tile.tilePx.y + tile.tilePx.h - H - TEXT_PADDING),
                                  W, H};
            Render::GL::gl()->renderRect(
                ctx, labelBox.copy().expand(TEXT_PADDING).round(),
                multiplyAlpha(TEXT_BACKPLATE, VISIBLE),
                {.damage = &FULL_DAMAGE, .round = std::max(1, TEXT_PADDING)});
            Render::GL::gl()->renderTexture(
                ctx, TEXT.texture, labelBox,
                {.damage = &FULL_DAMAGE, .a = static_cast<float>(VISIBLE)});
        }
    }

    const auto TAPE_TEXT_COLOR = CHyprColor(static_cast<uint64_t>(*PTAPETEXT()));
    const int  TAPE_TEXT_SIZE = std::max(1, static_cast<int>(std::round(*PTAPETEXTSIZE() * SCALE)));
    for (const auto& tape : tapeFrames) {
        if (tape.index >= workspaces.size())
            continue;
        const auto& entry = workspaces[tape.index];
        const auto& item  = entry.item;
        const auto& LABEL = item.label;
        if (LABEL.empty() || tape.boxPx.w <= 8 * SCALE || tape.boxPx.h <= 8 * SCALE)
            continue;
        // Keep the activity marker independent of the font's glyph coverage.
        if (item.active && std::min(tape.boxPx.w, tape.boxPx.h) >= 20 * SCALE) {
            const int  radius = std::max(1, static_cast<int>(std::round(4 * SCALE)));
            const CBox dot{tape.boxPx.x + 7 * SCALE, tape.boxPx.y + 7 * SCALE, 2.0 * radius,
                           2.0 * radius};
            Render::GL::gl()->renderRect(ctx, dot.copy().expand(2 * SCALE).round(),
                                         multiplyAlpha(TEXT_BACKPLATE, VISIBLE),
                                         {.damage = &FULL_DAMAGE, .round = radius * 2});
            Render::GL::gl()->renderRect(ctx, dot, multiplyAlpha(TAPE_TEXT_COLOR, VISIBLE),
                                         {.damage = &FULL_DAMAGE, .round = radius});
        }
        const auto monitorLabel = trimmedLower(configStringOr(PTAPEMONITORLABEL(), "off"));
        const bool SHOW_MONITOR_NUMBERS =
            monitorLabel == "number" || monitorLabel == "numbers" || monitorLabel == "numeric";
        const bool SHOW_MONITOR_NAMES = monitorLabel == "name" || monitorLabel == "names";
        std::vector<std::string> lines{LABEL};
        if (monitorScope.showsAllWorkspaces() && entry.workspace &&
            (SHOW_MONITOR_NUMBERS || SHOW_MONITOR_NAMES)) {
            if (const auto source = entry.workspace->m_monitor.lock()) {
                if (SHOW_MONITOR_NUMBERS) {
                    const auto NUMBER = std::max<int64_t>(1, source->m_id + 1);
                    lines.front()     = "M" + std::to_string(NUMBER) + " : " + lines.front();
                } else {
                    const auto combined = source->m_name + " · " + lines.front();
                    if (tape.boxPx.w >= (combined.size() + 1) * TAPE_TEXT_SIZE)
                        lines.front() = combined;
                    else
                        lines.push_back(source->m_name);
                }
            }
        }
        const int  MAX_WIDTH = std::max(1, static_cast<int>(tape.boxPx.w - 8.0 * SCALE));
        const auto TEXT = labels.textureForLines(lines, TAPE_TEXT_SIZE, MAX_WIDTH, TAPE_TEXT_COLOR,
                                                 TEXT_FONT.empty() ? "Sans" : TEXT_FONT);
        if (!TEXT.texture)
            continue;
        const double fit = std::min(1.0, (tape.boxPx.h - 8.0 * SCALE) / TEXT.size.y);
        const double W   = TEXT.size.x * fit;
        const double H   = TEXT.size.y * fit;
        CBox         labelBox{tape.boxPx.x + (tape.boxPx.w - W) / 2.0,
                              tape.boxPx.y + tape.boxPx.h - H - 4.0 * SCALE, W, H};
        if (!tape.placeholder)
            Render::GL::gl()->renderRect(
                ctx, labelBox.copy().expand(3.0 * SCALE).round(),
                multiplyAlpha(TEXT_BACKPLATE, VISIBLE),
                {.damage = &FULL_DAMAGE, .round = static_cast<int>(3 * SCALE)});
        Render::GL::gl()->renderTexture(ctx, TEXT.texture, labelBox,
                                        {.damage = &FULL_DAMAGE, .a = static_cast<float>(VISIBLE)});
    }

    if (SHOW_PROMPT) {
        const int PADDING   = std::max(4, static_cast<int>(std::round(8.0 * SCALE)));
        const int FONT_SIZE = std::max(1, static_cast<int>(std::round((TEXT_SIZE + 2) * SCALE)));
        const int MAX_WIDTH =
            std::max(1, static_cast<int>(std::round(tapeLayout.gridArea.w * SCALE * 0.72)));
        std::vector<std::string> lines;
        const double             filterBottom =
            filterMode && !overlaySuspended && Overview::controller().active().get() == this ?
            drawFilterBox(ctx, SCALE, VISIBLE) :
            0;
        if (SHOW_FILTER && !filterBottom)
            lines.push_back("Filter: " + filterQuery + (filterMode ? "_" : ""));
        if (TRUNCATED) {
            std::string hint = "Showing " + std::to_string(previews.size()) + " of " +
                std::to_string(matchedWindowCount) +
                (SHOW_FILTER ? " matching windows" : " windows");
            if (!filterMode)
                hint += " - press / to filter";
            lines.push_back(std::move(hint));
        }
        if (previews.empty() && !filterQuery.empty())
            lines.push_back("No matches");

        const auto TEXT = labels.textureForLines(lines, FONT_SIZE, MAX_WIDTH, TEXT_COLOR,
                                                 TEXT_FONT.empty() ? "Sans" : TEXT_FONT);
        if (TEXT.texture) {
            const auto& area = tapeLayout.gridArea;
            CBox        promptBox{
                std::round(area.middle().x * SCALE - TEXT.size.x / 2.0),
                std::round(
                    std::max(area.y * SCALE - TEXT.size.y / 2.0, filterBottom + 2.0 * PADDING)),
                TEXT.size.x,
                TEXT.size.y,
            };
            Render::GL::gl()->renderRect(ctx, promptBox.copy().expand(PADDING).round(),
                                         multiplyAlpha(TEXT_BACKPLATE, VISIBLE),
                                         {.damage = &FULL_DAMAGE, .round = std::max(1, PADDING)});
            Render::GL::gl()->renderTexture(
                ctx, TEXT.texture, promptBox,
                {.damage = &FULL_DAMAGE, .a = static_cast<float>(VISIBLE)});
        }
    }

    labels.endFrame();
}
