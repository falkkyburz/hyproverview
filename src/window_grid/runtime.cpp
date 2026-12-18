#include "runtime.hpp"

#include "../core/strings.hpp"

#include <hyprland/src/desktop/view/window/Window.hpp>
#include <hyprland/src/workspace/HLWorkspace.hpp>

namespace Hypro::WindowGridRuntime {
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
}
