#include "runtime.hpp"

#include "../core/strings.hpp"
#include "../core/window_grid.hpp"

#include <hyprland/src/desktop/state/FocusState.hpp>
#include <hyprland/src/desktop/state/GlobalWindowController.hpp>
#include <hyprland/src/desktop/state/WindowState.hpp>
#include <hyprland/src/desktop/view/window/Window.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/workspace/HLWorkspace.hpp>
#include <hyprland/src/pointer/PointerController.hpp>

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace Hypro::WindowGridRuntime {
    namespace {
        std::string uniqueGroupKey(std::size_t index) {
            return "window:" + std::to_string(index);
        }

        std::string groupKeyForWindow(const SWindowSnapshot& snapshot, std::size_t index) {
            if (snapshot.window) {
                for (const auto& candidate : {snapshot.window->metadata().appID(),
                                              snapshot.window->metadata().initialAppID()}) {
                    const auto KEY = trimmedLower(candidate);
                    if (!KEY.empty())
                        return "app:" + KEY;
                }
            }

            if (!snapshot.appID.empty()) {
                const auto KEY = trimmedLower(snapshot.appID);
                if (!KEY.empty())
                    return "app:" + KEY;
            }

            return uniqueGroupKey(index);
        }

        PHLWORKSPACE activeWorkspaceFor(PHLMONITOR monitor) {
            if (!monitor) {
                const auto FOCUS = Desktop::focusState();
                if (FOCUS)
                    monitor = FOCUS->monitor();
            }

            return monitor ? monitor->m_activeWorkspace : nullptr;
        }
    }

    bool isPreviewableWindow(const PHLWINDOW& window) {
        if (!window || !window->mapped() || window->isHidden() || !window->m_workspace)
            return false;

        const auto CURRENT = window->size(Desktop::View::IGeometric::GEOMETRIC_CURRENT);
        return CURRENT.x > 1 && CURRENT.y > 1;
    }

    std::string windowTitle(const PHLWINDOW& window) {
        if (!window)
            return "";

        if (!window->metadata().title().empty())
            return window->metadata().title();

        return window->metadata().initialTitle();
    }

    std::string windowClass(const PHLWINDOW& window) {
        if (!window)
            return "";

        if (!window->metadata().appID().empty())
            return window->metadata().appID();

        return window->metadata().initialAppID();
    }

    std::string searchableWindowText(const PHLWINDOW& window) {
        if (!window)
            return "";

        const auto& metadata = window->metadata();
        auto text = metadata.title() + " " + metadata.appID() + " " + metadata.initialTitle() +
            " " + metadata.initialAppID();
        if (const auto& workspace = window->m_workspace) {
            text += " " + workspace->displayName() + " " + workspace->addressableName();
            if (const auto id = workspace->numberedID())
                text += " " + std::to_string(*id);
        }
        return lowercase(std::move(text));
    }

    SWindowSnapshot snapshotWindow(const PHLWINDOW& window) {
        SWindowSnapshot snapshot;
        if (!window)
            return snapshot;

        const auto CURRENT       = window->size(Desktop::View::IGeometric::GEOMETRIC_CURRENT);
        snapshot.window          = window;
        snapshot.title           = windowTitle(window);
        snapshot.appID           = windowClass(window);
        snapshot.searchableLower = searchableWindowText(window);
        snapshot.size            = {CURRENT.x, CURRENT.y};
        return snapshot;
    }

    EGrouping parseGrouping(const std::string& name) {
        const auto KEY = trimmedLower(name);

        if (KEY == "app" || KEY == "application" || KEY == "application_grouped" ||
            KEY == "group_app" || KEY == "group_by_app" || KEY == "grouped_by_app")
            return EGrouping::APPLICATION;

        return EGrouping::NATURAL;
    }

    std::vector<SWindowSnapshot> collectPreviewableWindows(PHLMONITOR             monitor,
                                                           const SCollectOptions& options) {
        const auto TARGET_WORKSPACE =
            options.excludeMonitorActiveWorkspace ? activeWorkspaceFor(monitor) : PHLWORKSPACE{};

        std::vector<SWindowSnapshot> result;
        const auto&                  WINDOWS = Desktop::windowState()->windows();
        result.reserve(WINDOWS.size());

        for (const auto& window : WINDOWS) {
            if (!isPreviewableWindow(window))
                continue;

            if (options.excludeMonitorActiveWorkspace && TARGET_WORKSPACE &&
                window->m_workspace == TARGET_WORKSPACE)
                continue;

            result.push_back(snapshotWindow(window));
        }

        return orderWindows(std::move(result), options.grouping);
    }

    std::vector<SWindowSnapshot> filterWindows(const std::vector<SWindowSnapshot>& windows,
                                               const std::string&                  query) {
        const auto TOKENS = queryTokens(query);
        if (TOKENS.empty())
            return windows;

        std::vector<SWindowSnapshot> result;
        result.reserve(windows.size());
        for (const auto& snapshot : windows) {
            if (matchesQuery(snapshot.searchableLower, TOKENS))
                result.push_back(snapshot);
        }

        return result;
    }

    std::vector<SWindowSnapshot> orderWindows(std::vector<SWindowSnapshot> windows,
                                              EGrouping                    grouping) {
        if (windows.empty() || grouping == EGrouping::NATURAL)
            return windows;

        std::vector<std::string> keys;
        keys.reserve(windows.size());
        for (std::size_t i = 0; i < windows.size(); ++i)
            keys.push_back(groupKeyForWindow(windows[i], i));

        std::vector<SWindowSnapshot> ordered;
        ordered.reserve(windows.size());
        for (const auto index : stableGroupOrder(keys))
            ordered.push_back(std::move(windows[index]));

        return ordered;
    }

    bool focusWindow(const PHLWINDOW& window, bool warpPointer) {
        if (!window || !window->mapped() || !window->m_workspace)
            return false;

        const auto FOCUS = Desktop::focusState();
        if (!FOCUS)
            return false;

        FOCUS->fullWindowFocus(window, Desktop::FOCUS_REASON_KEYBIND);

        const auto& POINTER = Pointer::pointerController();
        if (warpPointer && POINTER)
            POINTER->warpTo(window->middle());

        return true;
    }

    bool moveWindowToWorkspace(const PHLWINDOW& window, PHLWORKSPACE workspace) {
        if (!window || !workspace)
            return false;

        const auto& CONTROLLER = Desktop::globalWindowController();
        if (!CONTROLLER)
            return false;

        if (window->m_workspace != workspace)
            CONTROLLER->moveWindowToWorkspace(window, workspace);

        return true;
    }

    bool bringWindowToActiveWorkspace(const PHLWINDOW& window, PHLMONITOR monitor) {
        if (!window || !window->mapped() || !window->m_workspace)
            return false;

        const auto TARGET_WORKSPACE = activeWorkspaceFor(monitor);
        if (!TARGET_WORKSPACE)
            return false;

        if (window->m_workspace != TARGET_WORKSPACE) {
            const auto& CONTROLLER = Desktop::globalWindowController();
            if (!CONTROLLER)
                return false;
            CONTROLLER->moveWindowToWorkspace(window, TARGET_WORKSPACE);
        }

        return true;
    }

    bool focusAndBringWindow(const PHLWINDOW& window, bool bring, bool warpPointer) {
        if (!window || !window->mapped() || !window->m_workspace)
            return false;

        if (bring && !bringWindowToActiveWorkspace(window))
            return false;

        return focusWindow(window, warpPointer);
    }
}
