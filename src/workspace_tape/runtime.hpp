#pragma once

#include "core/drag_drop.hpp"
#include "core/workspace_tape.hpp"

#include <hyprland/src/desktop/DesktopTypes.hpp>

#include <string>
#include <vector>

namespace Hypro::WorkspaceTapeRuntime {
    struct SCollectOptions {
        bool includeSpecial     = false;
        bool onlyMonitor        = false;
        bool includePlaceholder = false;
    };

    // Workspace key used by SWorkspaceTapeItem::key: the addressable name
    // ("3", "named", "special:name").
    std::string                     workspaceKey(const PHLWORKSPACE& workspace);
    PHLWORKSPACE                    findWorkspaceByKey(const std::string& key);
    PHLMONITOR                      activeMonitor();
    std::string                     nextWorkspaceKey(PHLMONITOR monitor = nullptr);

    std::vector<PHLWORKSPACE>       collectWorkspaces(PHLMONITOR             monitor = nullptr,
                                                      const SCollectOptions& options = {});
    std::vector<SWorkspaceTapeItem> collectWorkspaceTapeItems(PHLMONITOR monitor = nullptr,
                                                              const SCollectOptions& options = {});

    SWorkspaceTapeItem              workspaceTapeItem(const PHLWORKSPACE& workspace,
                                                      const PHLMONITOR&   monitor = nullptr);

    // Creates the workspace for key if it does not exist yet and marks it ready.
    // Numbered keys create numbered workspaces; "special:..." keys create special
    // workspaces; any other key creates a named workspace.
    PHLWORKSPACE resolveOrCreateWorkspace(const std::string& key, PHLMONITOR monitor = nullptr);
    PHLWORKSPACE createNextWorkspace(PHLMONITOR monitor = nullptr);

    // Switches the given monitor (or the active monitor) to the workspace. Regular
    // workspaces owned by another monitor are moved to the target monitor first.
    bool switchMonitorToWorkspace(PHLWORKSPACE workspace, PHLMONITOR monitor = nullptr);
    bool switchMonitorToWorkspaceKey(const std::string& key, PHLMONITOR monitor = nullptr);

    // Workspace-level move: delegates placement within the target workspace to
    // Hyprland's layout via moveWindowToWorkspace.
    bool moveWindowToWorkspace(PHLWINDOW window, PHLWORKSPACE workspace, bool switchMonitor = false,
                               PHLMONITOR monitor = nullptr);
    bool moveWindowToWorkspaceKey(PHLWINDOW window, const std::string& key,
                                  PHLMONITOR monitor = nullptr, bool switchMonitor = false);
    bool moveWindowToDropTarget(PHLWINDOW window, const SDropTarget& target,
                                const std::vector<SWorkspaceTapeItem>& items,
                                PHLMONITOR monitor = nullptr, bool createWorkspace = true,
                                bool switchMonitor = false);
}
