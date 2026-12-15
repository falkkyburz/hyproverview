#pragma once

#include "../core/types.hpp"

#include <hyprland/src/desktop/DesktopTypes.hpp>

#include <string>
#include <vector>

namespace Hypro::WindowGridRuntime {
    enum class EGrouping {
        NATURAL,
        APPLICATION,
    };

    struct SWindowSnapshot {
        PHLWINDOW   window;
        std::string title;
        std::string appID;
        std::string searchableLower;
        SSize       size;
    };

    struct SCollectOptions {
        EGrouping grouping                      = EGrouping::NATURAL;
        bool      excludeMonitorActiveWorkspace = false;
    };

    bool                         isPreviewableWindow(const PHLWINDOW& window);
    std::string                  windowTitle(const PHLWINDOW& window);
    std::string                  windowClass(const PHLWINDOW& window);
    std::string                  searchableWindowText(const PHLWINDOW& window);
    SWindowSnapshot              snapshotWindow(const PHLWINDOW& window);

    EGrouping                    parseGrouping(const std::string& name);

    std::vector<SWindowSnapshot> collectPreviewableWindows(PHLMONITOR             monitor = nullptr,
                                                           const SCollectOptions& options = {});
    std::vector<SWindowSnapshot> filterWindows(const std::vector<SWindowSnapshot>& windows,
                                               const std::string&                  query);
    std::vector<SWindowSnapshot> orderWindows(std::vector<SWindowSnapshot> windows,
                                              EGrouping                    grouping);

    bool                         focusWindow(const PHLWINDOW& window, bool warpPointer = true);
    bool moveWindowToWorkspace(const PHLWINDOW& window, PHLWORKSPACE workspace);
    bool bringWindowToActiveWorkspace(const PHLWINDOW& window, PHLMONITOR monitor = nullptr);
    bool focusAndBringWindow(const PHLWINDOW& window, bool bring = false, bool warpPointer = true);
}
