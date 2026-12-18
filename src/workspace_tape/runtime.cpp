#include "runtime.hpp"

#include <hyprland/src/desktop/state/FocusState.hpp>
#include <hyprland/src/desktop/state/GlobalWindowController.hpp>
#include <hyprland/src/desktop/view/window/Window.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/state/MonitorState.hpp>
#include <hyprland/src/state/workspace/PlacementController.hpp>
#include <hyprland/src/state/workspace/State.hpp>
#include <hyprland/src/workspace/HLWorkspace.hpp>

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <limits>
#include <optional>
#include <system_error>
#include <utility>

namespace Hypro::WorkspaceTapeRuntime {
    namespace {
        bool isSpecial(const PHLWORKSPACE& workspace) {
            return workspace && workspace->type() == Workspace::eWorkspaceType::SPECIAL;
        }

        bool isNamed(const PHLWORKSPACE& workspace) {
            return workspace && !isSpecial(workspace) && !workspace->numberedID().has_value();
        }

        bool isUsableMonitor(const PHLMONITOR& monitor) {
            return monitor && monitor->m_enabled && monitor->m_transformedSize.x > 0.0 &&
                monitor->m_transformedSize.y > 0.0;
        }

        std::optional<uint32_t> parseNumberedKey(const std::string& key) {
            if (key.empty())
                return std::nullopt;

            uint32_t    value = 0;
            const char* begin = key.data();
            const char* end   = key.data() + key.size();
            const auto  RES   = std::from_chars(begin, end, value);
            if (RES.ec != std::errc{} || RES.ptr != end || value == 0)
                return std::nullopt;
            return value;
        }
    }

    std::string workspaceKey(const PHLWORKSPACE& workspace) {
        if (!workspace)
            return {};
        return workspace->addressableName();
    }

    PHLWORKSPACE findWorkspaceByKey(const std::string& key) {
        if (key.empty() || !State::Workspace::state())
            return nullptr;

        return State::Workspace::state()->query().input(key).run();
    }

    PHLMONITOR activeMonitor() {
        if (const auto FOCUSED = Desktop::focusState() ? Desktop::focusState()->monitor() : nullptr;
            isUsableMonitor(FOCUSED))
            return FOCUSED;

        if (!State::monitorState())
            return nullptr;

        for (const auto& monitor : State::monitorState()->monitors()) {
            if (isUsableMonitor(monitor))
                return monitor;
        }

        const auto& MONITORS = State::monitorState()->monitors();
        return MONITORS.empty() ? nullptr : MONITORS.front();
    }

    std::string nextWorkspaceKey(PHLMONITOR monitor) {
        uint64_t highest = 0;

        if (State::Workspace::state()) {
            for (const auto& workspace : State::Workspace::state()->workspacesCopy()) {
                if (!workspace)
                    continue;
                if (monitor && workspace->m_monitor.lock() != monitor)
                    continue;

                const auto ID = workspace->numberedID();
                if (ID)
                    highest = std::max<uint64_t>(highest, *ID);
            }
        }

        const uint64_t NEXT = std::min<uint64_t>(
            highest + 1, std::numeric_limits<Workspace::WorkspaceIDContainer>::max());
        return std::to_string(NEXT == 0 ? 1 : NEXT);
    }

    std::vector<PHLWORKSPACE> collectWorkspaces(PHLMONITOR             monitor,
                                                const SCollectOptions& options) {
        std::vector<PHLWORKSPACE> result;

        if (!monitor)
            monitor = activeMonitor();
        if (!State::Workspace::state())
            return result;

        for (const auto& workspace : State::Workspace::state()->workspacesCopy()) {
            if (!workspace)
                continue;

            const auto SPECIAL = isSpecial(workspace);
            if (SPECIAL && !options.includeSpecial)
                continue;

            const auto SOURCE_MONITOR = workspace->m_monitor.lock();
            if (!SOURCE_MONITOR && !SPECIAL)
                continue;

            if (monitor && options.onlyMonitor && SOURCE_MONITOR != monitor)
                continue;

            result.push_back(workspace);
        }

        std::stable_sort(result.begin(), result.end(),
                         [](const PHLWORKSPACE& lhs, const PHLWORKSPACE& rhs) {
                             const int LHS_RANK = lhs->numberedID() ? 0 : (isNamed(lhs) ? 1 : 2);
                             const int RHS_RANK = rhs->numberedID() ? 0 : (isNamed(rhs) ? 1 : 2);
                             if (LHS_RANK != RHS_RANK)
                                 return LHS_RANK < RHS_RANK;

                             if (LHS_RANK == 0)
                                 return *lhs->numberedID() < *rhs->numberedID();

                             return lhs->addressableName() < rhs->addressableName();
                         });

        return result;
    }

    SWorkspaceTapeItem workspaceTapeItem(const PHLWORKSPACE& workspace) {
        SWorkspaceTapeItem item;
        if (!workspace)
            return item;

        item.key     = workspaceKey(workspace);
        item.label   = workspace->displayName().empty() ? item.key : workspace->displayName();
        item.special = isSpecial(workspace);

        if (const auto source = workspace->m_monitor.lock()) {
            item.active = workspace == source->m_activeWorkspace ||
                workspace == source->m_activeSpecialWorkspace;
            if (source->m_size.y > 0)
                item.sourceAspect = source->m_size.x / source->m_size.y;
        }

        return item;
    }

    std::vector<SWorkspaceTapeItem> collectWorkspaceTapeItems(PHLMONITOR             monitor,
                                                              const SCollectOptions& options) {
        if (!monitor)
            monitor = activeMonitor();

        std::vector<SWorkspaceTapeItem> items;
        for (const auto& workspace : collectWorkspaces(monitor, options))
            items.push_back(workspaceTapeItem(workspace));

        if (options.includePlaceholder) {
            SWorkspaceTapeItem placeholder;
            placeholder.key         = nextWorkspaceKey(monitor);
            placeholder.label       = "+";
            placeholder.placeholder = true;
            items.push_back(std::move(placeholder));
        }

        return items;
    }

    PHLWORKSPACE resolveOrCreateWorkspace(const std::string& key, PHLMONITOR monitor) {
        if (key.empty() || !State::Workspace::state())
            return nullptr;

        if (const auto EXISTING = findWorkspaceByKey(key); EXISTING)
            return EXISTING;

        if (!monitor)
            monitor = activeMonitor();
        if (!monitor)
            return nullptr;

        PHLWORKSPACE created;
        if (const auto NUMBER = parseNumberedKey(key); NUMBER) {
            created = State::Workspace::state()->createNumbered(
                Workspace::SWorkspaceNumberedID{*NUMBER}, monitor);
        } else if (key == "special" || key.starts_with("special:")) {
            created = State::Workspace::state()->createSpecial(key, monitor);
        } else {
            created = State::Workspace::state()->createNamed(key, monitor);
        }

        if (created)
            created->ready();
        return created;
    }

    PHLWORKSPACE createNextWorkspace(PHLMONITOR monitor) {
        if (!monitor)
            monitor = activeMonitor();
        if (!monitor)
            return nullptr;

        return resolveOrCreateWorkspace(nextWorkspaceKey(monitor), monitor);
    }

    bool switchMonitorToWorkspace(PHLWORKSPACE workspace, PHLMONITOR monitor) {
        if (!workspace)
            return false;

        if (!monitor)
            monitor = activeMonitor();
        if (!monitor)
            return false;

        const auto WORKSPACE_MONITOR = workspace->m_monitor.lock();
        if (WORKSPACE_MONITOR && WORKSPACE_MONITOR != monitor) {
            if (!isSpecial(workspace) && State::Workspace::placementController()) {
                State::Workspace::placementController()->moveWorkspaceToMonitor(workspace, monitor,
                                                                                true, true, true);
            } else if (isSpecial(workspace)) {
                workspace->m_monitor = monitor;
            }
        }

        monitor->changeWorkspace(workspace, Monitor::WORKSPACE_CHANGE_INTERNAL);
        return monitor->m_activeWorkspace == workspace ||
            monitor->m_activeSpecialWorkspace == workspace;
    }

    bool switchMonitorToWorkspaceKey(const std::string& key, PHLMONITOR monitor) {
        return switchMonitorToWorkspace(findWorkspaceByKey(key), monitor);
    }

    bool moveWindowToWorkspace(PHLWINDOW window, PHLWORKSPACE workspace, bool switchMonitor,
                               PHLMONITOR monitor) {
        if (!window || !workspace || !Desktop::globalWindowController())
            return false;

        if (window->m_workspace == workspace)
            return true;

        Desktop::globalWindowController()->moveWindowToWorkspace(window, workspace);

        if (switchMonitor)
            switchMonitorToWorkspace(workspace, monitor);

        return true;
    }

    bool moveWindowToWorkspaceKey(PHLWINDOW window, const std::string& key, PHLMONITOR monitor,
                                  bool switchMonitor) {
        if (!window || key.empty())
            return false;

        const auto WORKSPACE = resolveOrCreateWorkspace(key, monitor);
        if (!WORKSPACE)
            return false;

        return moveWindowToWorkspace(window, WORKSPACE, switchMonitor, monitor);
    }

    bool moveWindowToDropTarget(PHLWINDOW window, const SDropTarget& target,
                                const std::vector<SWorkspaceTapeItem>& items, PHLMONITOR monitor,
                                bool createWorkspace, bool switchMonitor) {
        if (!window)
            return false;
        if (target.kind == EDropTargetKind::NONE)
            return false;

        std::string key = target.workspaceKey;
        if (key.empty() && target.workspaceIndex >= 0 &&
            target.workspaceIndex < static_cast<int>(items.size()))
            key = items[static_cast<size_t>(target.workspaceIndex)].key;

        if (target.kind == EDropTargetKind::CREATE_WORKSPACE) {
            if (!createWorkspace)
                return false;
            if (key.empty() || findWorkspaceByKey(key))
                key = nextWorkspaceKey(monitor);
        }

        if (key.empty())
            return false;

        const auto WORKSPACE = resolveOrCreateWorkspace(key, monitor);
        if (!WORKSPACE)
            return false;

        return moveWindowToWorkspace(window, WORKSPACE, switchMonitor, monitor);
    }
}
