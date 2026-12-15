#pragma once

#include <hyprland/src/config/ConfigValue.hpp>
#include <string>

#include "core/strings.hpp"

namespace Hypro {
    inline std::string configStringOr(const CConfigValue<Config::STRING>& value,
                                      const std::string&                  fallback) {
        try {
            return *value;
        } catch (...) { return fallback; }
    }
}
