#pragma once

#include <hyprland/src/config/ConfigValue.hpp>
#include <hyprland/src/config/shared/complex/ComplexDataTypes.hpp>
#include <string>

namespace Hypro {
    inline bool hyprBlurEnabled() {
        static const CConfigValue<Config::BOOL> value("decoration:blur:enabled");
        return *value;
    }

    inline bool hyprAnimationsEnabled() {
        static const CConfigValue<Config::BOOL> value("animations:enabled");
        return *value;
    }

    inline std::string hyprFontFamily() {
        static const CConfigValue<Config::STRING> value("misc:font_family");
        const auto                                font = *value;
        return font.empty() ? "Sans" : font;
    }

    inline const Config::CGradientValueData& hyprActiveBorder() {
        static const Config::CGradientValueData                FALLBACK{CHyprColor{0xffffffff}};
        static const CConfigValue<Config::IComplexConfigValue> value("general:col.active_border");
        const auto* const data = static_cast<const Config::CGradientValueData*>(value.ptr());
        return data ? *data : FALLBACK;
    }

    inline const Config::CGradientValueData& hyprInactiveBorder() {
        static const Config::CGradientValueData                FALLBACK{CHyprColor{0xff444444}};
        static const CConfigValue<Config::IComplexConfigValue> value("general:col.inactive_border");
        const auto* const data = static_cast<const Config::CGradientValueData*>(value.ptr());
        return data ? *data : FALLBACK;
    }
}
