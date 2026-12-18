#pragma once

#include <hyprland/src/config/ConfigValue.hpp>
#include <hyprland/src/config/values/ConfigValues.hpp>

#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace HyproConfigDetail {
    inline Config::Values::SIntValueOptions intRange(Config::INTEGER min, Config::INTEGER max) {
        Config::Values::SIntValueOptions options;
        options.min = min;
        options.max = max;
        return options;
    }

    inline Config::Values::SFloatValueOptions floatRange(Config::FLOAT min, Config::FLOAT max) {
        Config::Values::SFloatValueOptions options;
        options.min = min;
        options.max = max;
        return options;
    }

    inline Config::Values::SBoolValueOptions boolOptions() {
        return {};
    }

    inline Config::Values::SColorValueOptions colorOptions() {
        return {};
    }

    inline Config::Values::SStringValueOptions stringOptions() {
        return {};
    }

    inline Config::Values::SStringValueOptions choice(std::initializer_list<const char*> values) {
        std::vector<std::string> allowed;
        allowed.reserve(values.size());
        for (const auto* value : values)
            allowed.emplace_back(value);

        Config::Values::SStringValueOptions options;
        options.validator = Config::Values::strChoice(std::move(allowed));
        return options;
    }
}

#define HYPRO_SETTINGS(X)                                                                          \
    X(CIntValue, INTEGER, PGAP, "gap_size", "gap between window previews", 24,                     \
      HyproConfigDetail::intRange(0, 512))                                                         \
    X(CIntValue, INTEGER, PMARGIN, "margin", "margin around the window grid", 48,                  \
      HyproConfigDetail::intRange(0, 512))                                                         \
    X(CColorValue, INTEGER, PBACKGROUND, "background", "overview background color", 0x66101014,    \
      HyproConfigDetail::colorOptions())                                                           \
    X(CIntValue, INTEGER, PBORDERSIZE, "border_size", "window tile border size", 3,                \
      HyproConfigDetail::intRange(0, 64))                                                          \
    X(CStringValue, STRING, PMONITORSCOPE, "monitor_scope",                                        \
      "scope: current, all, per-monitor or all-monitors", "all",                                   \
      HyproConfigDetail::choice({"current", "all", "per-monitor", "all-monitors"}))                \
    X(CBoolValue, BOOL, PNAVIGATIONWRAP, "navigation_wrap", "wrap grid and tape navigation",       \
      false, HyproConfigDetail::boolOptions())                                                     \
    X(CStringValue, STRING, PWINDOWORDER, "window_order", "order: natural, app, workspace or mru", \
      "mru", HyproConfigDetail::choice({"natural", "app", "application", "workspace", "mru"}))     \
    X(CStringValue, STRING, PINITIALSELECTION, "initial_selection",                                \
      "opening selection: auto, pointer, first, current or previous", "first",                     \
      HyproConfigDetail::choice({"auto", "pointer", "first", "current", "previous"}))              \
    X(CIntValue, INTEGER, PMAXWINDOWS, "max_windows",                                              \
      "maximum window previews shown (1-128; filtering still searches all windows)", 64,           \
      HyproConfigDetail::intRange(1, 128))                                                         \
    X(CBoolValue, BOOL, PMOVETOOVERVIEWMONITOR, "move_to_overview_monitor",                        \
      "move the selected workspace to the overview monitor on activation", true,                   \
      HyproConfigDetail::boolOptions())                                                            \
    X(CIntValue, INTEGER, PTAPEGAP, "tape_gap", "gap between workspace tape tiles", 12,            \
      HyproConfigDetail::intRange(0, 512))                                                         \
    X(CIntValue, INTEGER, PTAPEMARGIN, "tape_margin", "workspace tape margin", 24,                 \
      HyproConfigDetail::intRange(0, 512))                                                         \
    X(CIntValue, INTEGER, PTAPEHEIGHT, "tape_height", "workspace tape thickness", 120,             \
      HyproConfigDetail::intRange(1, 1000))                                                        \
    X(CStringValue, STRING, PTAPEPOSITION, "tape_position", "top, bottom, left or right", "top",   \
      HyproConfigDetail::choice({"top", "bottom", "left", "right", "up", "down"}))                 \
    X(CColorValue, INTEGER, PTAPEBACKGROUND, "tape_background", "workspace tape tile background",  \
      0xCC1A1A22, HyproConfigDetail::colorOptions())                                               \
    X(CColorValue, INTEGER, PTAPEDROPBORDER, "tape_drop_border_col",                               \
      "workspace tape tile border while a window is dragged over it", 0xFFFFCC66,                  \
      HyproConfigDetail::colorOptions())                                                           \
    X(CIntValue, INTEGER, PTAPETEXTSIZE, "tape_text_size", "workspace tape label text size", 12,   \
      HyproConfigDetail::intRange(1, 128))                                                         \
    X(CBoolValue, BOOL, PSHOWNEWWORKSPACE, "show_new_workspace",                                   \
      "show a placeholder tile for creating a workspace", true, HyproConfigDetail::boolOptions())  \
    X(CBoolValue, BOOL, PTAPESHOWSPECIALS, "tape_show_specials",                                   \
      "include special workspaces in the workspace tape", false, HyproConfigDetail::boolOptions()) \
    X(CStringValue, STRING, PTAPEMONITORLABEL, "tape_monitor_label",                               \
      "workspace tape monitor labels: off, name or number", "off",                                 \
      HyproConfigDetail::choice({"off", "name", "number"}))                                        \
    X(CBoolValue, BOOL, PTAPELIVEPREVIEWS, "tape_live_previews",                                   \
      "render live workspace thumbnails on the workspace tape", true,                              \
      HyproConfigDetail::boolOptions())                                                            \
    X(CIntValue, INTEGER, PDRAGTHRESHOLD, "drag_threshold",                                        \
      "pixels of movement before a window press becomes a drag", 6,                                \
      HyproConfigDetail::intRange(0, 512))                                                         \
    X(CStringValue, STRING, PKEYSLEFT, "keys_left", "window grid left keys", "a,h,left",           \
      HyproConfigDetail::stringOptions())                                                          \
    X(CStringValue, STRING, PKEYSRIGHT, "keys_right", "window grid right keys", "d,l,right",       \
      HyproConfigDetail::stringOptions())                                                          \
    X(CStringValue, STRING, PKEYSUP, "keys_up", "window grid up keys", "w,k,up",                   \
      HyproConfigDetail::stringOptions())                                                          \
    X(CStringValue, STRING, PKEYSDOWN, "keys_down", "window grid down keys", "s,j,down",           \
      HyproConfigDetail::stringOptions())                                                          \
    X(CStringValue, STRING, PKEYSDEFAULTACTION, "keys_default_action", "default action keys",      \
      "return,enter,space,g,f", HyproConfigDetail::stringOptions())                                \
    X(CStringValue, STRING, PKEYSBRING, "keys_bring", "bring keys", "b,shift+return,shift+space",  \
      HyproConfigDetail::stringOptions())                                                          \
    X(CStringValue, STRING, PKEYSBRINGREPLACE, "keys_bring_replace", "bring replace keys",         \
      "shift+b", HyproConfigDetail::stringOptions())                                               \
    X(CStringValue, STRING, PKEYSCLOSE, "keys_close", "close keys", "escape,q",                    \
      HyproConfigDetail::stringOptions())                                                          \
    X(CStringValue, STRING, PKEYSFILTERTOGGLE, "keys_filter_toggle", "filter mode toggle keys",    \
      "/", HyproConfigDetail::stringOptions())                                                     \
    X(CStringValue, STRING, PKEYSFILTERCLOSE, "keys_filter_close", "filter mode exit keys",        \
      "escape", HyproConfigDetail::stringOptions())                                                \
    X(CStringValue, STRING, PKEYSFILTERBRING, "keys_filter_bring", "filter mode bring keys", "",   \
      HyproConfigDetail::stringOptions())                                                          \
    X(CStringValue, STRING, PKEYSFILTERBRINGREPLACE, "keys_filter_bring_replace",                  \
      "filter mode bring replace keys", "", HyproConfigDetail::stringOptions())                    \
    X(CStringValue, STRING, PKEYSFILTERLEFT, "keys_filter_left", "filter mode left keys",          \
      "left,super+a", HyproConfigDetail::stringOptions())                                          \
    X(CStringValue, STRING, PKEYSFILTERRIGHT, "keys_filter_right", "filter mode right keys",       \
      "right,super+d", HyproConfigDetail::stringOptions())                                         \
    X(CStringValue, STRING, PKEYSFILTERUP, "keys_filter_up", "filter mode up keys", "up,super+w",  \
      HyproConfigDetail::stringOptions())                                                          \
    X(CStringValue, STRING, PKEYSFILTERDOWN, "keys_filter_down", "filter mode down keys",          \
      "down,super+s", HyproConfigDetail::stringOptions())                                          \
    X(CStringValue, STRING, PKEYSFILTERCLEAR, "keys_filter_clear", "filter mode clear keys", "",   \
      HyproConfigDetail::stringOptions())                                                          \
    X(CStringValue, STRING, PKEYSTAPELEFT, "keys_tape_left", "workspace tape left keys", "",       \
      HyproConfigDetail::stringOptions())                                                          \
    X(CStringValue, STRING, PKEYSTAPERIGHT, "keys_tape_right", "workspace tape right keys", "",    \
      HyproConfigDetail::stringOptions())                                                          \
    X(CStringValue, STRING, PKEYSTOGGLEFOCUS, "keys_toggle_focus", "switch between grid and tape", \
      "tab,shift+tab", HyproConfigDetail::stringOptions())                                         \
    X(CBoolValue, BOOL, PSHOWWINDOWTEXT, "show_window_text", "show window title and class labels", \
      true, HyproConfigDetail::boolOptions())                                                      \
    X(CIntValue, INTEGER, PWINDOWTEXTSIZE, "window_text_size", "window text size", 14,             \
      HyproConfigDetail::intRange(1, 128))                                                         \
    X(CColorValue, INTEGER, PTEXTCOLOR, "text_color", "window and tape text color", 0xFFFFFFFF,    \
      HyproConfigDetail::colorOptions())                                                           \
    X(CColorValue, INTEGER, PTEXTBACKPLATE, "text_backplate_col", "text backplate color",          \
      0x99000000, HyproConfigDetail::colorOptions())                                               \
    X(CIntValue, INTEGER, PWINDOWTEXTPADDING, "window_text_padding", "window text padding", 6,     \
      HyproConfigDetail::intRange(0, 128))                                                         \
    X(CStringValue, STRING, PANIMATION, "animation", "none, fade, fade_scale or workspace_zoom",   \
      "workspace_zoom",                                                                            \
      HyproConfigDetail::choice({"none", "fade", "fade_scale", "workspace_zoom"}))                 \
    X(CIntValue, INTEGER, PANIMATIONINMS, "animation_in_ms",                                       \
      "overview open animation duration in milliseconds", 250,                                     \
      HyproConfigDetail::intRange(0, 60000))                                                       \
    X(CIntValue, INTEGER, PANIMATIONOUTMS, "animation_out_ms",                                     \
      "overview close animation duration in milliseconds", 180,                                    \
      HyproConfigDetail::intRange(0, 60000))                                                       \
    X(CFloatValue, FLOAT, PANIMATIONSCALE, "animation_scale", "overview fade_scale start scale",   \
      0.96F, HyproConfigDetail::floatRange(0.01F, 1.0F))

namespace HyproConfig {
#define HYPRO_DECLARE_SETTING(factory, valueType, name, key, description, initial, options)        \
    inline constexpr auto                         name##Default = initial;                         \
    inline const CConfigValue<Config::valueType>& name() {                                         \
        static const CConfigValue<Config::valueType> value("plugin:hyproverview:" key);            \
        return value;                                                                              \
    }
    HYPRO_SETTINGS(HYPRO_DECLARE_SETTING)
#undef HYPRO_DECLARE_SETTING
}
