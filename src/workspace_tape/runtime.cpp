#include "runtime.hpp"

#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/workspace/HLWorkspace.hpp>

namespace Hypro::WorkspaceTapeRuntime {
    namespace {
        bool isSpecial(const PHLWORKSPACE& workspace) {
            return workspace && workspace->type() == Workspace::eWorkspaceType::SPECIAL;
        }
    }

    SWorkspaceTapeItem workspaceTapeItem(const PHLWORKSPACE& workspace) {
        SWorkspaceTapeItem item;
        if (!workspace)
            return item;

        item.key     = workspace->addressableName();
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
}
