#pragma once

#include <hyprland/src/desktop/DesktopTypes.hpp>

#include <string>

namespace Hypro::WindowGridRuntime {
    std::string windowTitle(const PHLWINDOW& window);
    std::string windowClass(const PHLWINDOW& window);
    std::string searchableWindowText(const PHLWINDOW& window);
}
