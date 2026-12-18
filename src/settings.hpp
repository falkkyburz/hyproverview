#pragma once

#include <hyprland/src/config/ConfigValue.hpp>

#define HYPRO_SETTINGS(X)                                                                          \
    X(CIntValue, INTEGER, PGAP, "gap_size", "gap between window previews", 24)                     \
    X(CIntValue, INTEGER, PMARGIN, "margin", "margin around the window grid", 48)                  \
    X(CColorValue, INTEGER, PBACKGROUND, "background", "overview background color", 0x66101014)    \
    X(CIntValue, INTEGER, PBACKGROUNDBLUR, "background_blur",                                      \
      "background blur applications (0, 1 or 2)", 1)                                               \
    X(CColorValue, INTEGER, PBORDER, "border_col", "window tile border color", 0x33FFFFFF)         \
    X(CColorValue, INTEGER, PHOVERBORDER, "hover_border_col", "selected window tile border color", \
      0xEE66CCFF)                                                                                  \
    X(CIntValue, INTEGER, PBORDERSIZE, "border_size", "window tile border size", 3)                \
    X(CStringValue, STRING, PMONITORSCOPE, "monitor_scope", "scope: current, all or per-monitor",  \
      "current")                                                                                   \
    X(CIntValue, INTEGER, PNAVIGATIONWRAP, "navigation_wrap", "wrap grid and tape navigation", 0)  \
    X(CStringValue, STRING, PWINDOWORDER, "window_order", "order: natural, app, workspace or mru", \
      "natural")                                                                                   \
    X(CStringValue, STRING, PINITIALSELECTION, "initial_selection",                                \
      "opening selection: auto, pointer, first, current or previous", "auto")                      \
    X(CIntValue, INTEGER, PMAXWINDOWS, "max_windows",                                              \
      "maximum window previews shown (1-128; filtering still searches all windows)", 64)           \
    X(CIntValue, INTEGER, PMOVETOOVERVIEWMONITOR, "move_to_overview_monitor",                      \
      "move the selected workspace to the overview monitor on activation", 0)                      \
    X(CIntValue, INTEGER, PTAPEGAP, "tape_gap", "gap between workspace tape tiles", 12)            \
    X(CIntValue, INTEGER, PTAPEMARGIN, "tape_margin", "workspace tape margin", 24)                 \
    X(CIntValue, INTEGER, PTAPEHEIGHT, "tape_height", "workspace tape thickness", 120)             \
    X(CStringValue, STRING, PTAPEPOSITION, "tape_position", "top, bottom, left or right", "top")   \
    X(CColorValue, INTEGER, PTAPEBACKGROUND, "tape_background", "workspace tape tile background",  \
      0xCC1A1A22)                                                                                  \
    X(CColorValue, INTEGER, PTAPEBORDER, "tape_border_col", "workspace tape tile border",          \
      0x33FFFFFF)                                                                                  \
    X(CColorValue, INTEGER, PTAPEACTIVEBORDER, "tape_active_border_col",                           \
      "active workspace tape tile border", 0xFF66CCFF)                                             \
    X(CColorValue, INTEGER, PTAPEACTIVEBG, "tape_active_background",                               \
      "active workspace tape tile background", 0xCC262633)                                         \
    X(CColorValue, INTEGER, PTAPEDROPBORDER, "tape_drop_border_col",                               \
      "workspace tape tile border while a window is dragged over it", 0xFFFFCC66)                  \
    X(CColorValue, INTEGER, PTAPEDROPBG, "tape_drop_background",                                   \
      "workspace tape tile background while a window is dragged over it", 0xCC332A1A)              \
    X(CColorValue, INTEGER, PTAPEPLACEHOLDER, "tape_placeholder_col",                              \
      "new workspace placeholder tile background", 0x661A1A22)                                     \
    X(CColorValue, INTEGER, PTAPETEXT, "tape_text_color", "workspace tape label color",            \
      0xFFFFFFFF)                                                                                  \
    X(CIntValue, INTEGER, PTAPETEXTSIZE, "tape_text_size", "workspace tape label text size", 12)   \
    X(CIntValue, INTEGER, PSHOWNEWWORKSPACE, "show_new_workspace",                                 \
      "show a placeholder tile for creating a workspace", 1)                                       \
    X(CIntValue, INTEGER, PTAPESHOWSPECIALS, "tape_show_specials",                                 \
      "include special workspaces in the workspace tape", 0)                                       \
    X(CIntValue, INTEGER, PTAPEMONITORNAMES, "tape_show_monitor_names",                            \
      "show monitor names on workspace tape labels across monitors", 0)                            \
    X(CIntValue, INTEGER, PTAPEMONITORNUMBERS, "tape_show_monitor_numbers",                        \
      "show numeric monitor labels (monitor:workspace) on workspace tape labels", 0)               \
    X(CIntValue, INTEGER, PTAPELIVEPREVIEWS, "tape_live_previews",                                 \
      "render live workspace thumbnails on the workspace tape", 1)                                 \
    X(CIntValue, INTEGER, PDRAGTHRESHOLD, "drag_threshold",                                        \
      "pixels of movement before a window press becomes a drag", 6)                                \
    X(CIntValue, INTEGER, PGESTUREOPEN, "gesture_open", "enable built-in trackpad swipe gestures", \
      0)                                                                                           \
    X(CIntValue, INTEGER, PGESTUREFINGERS, "gesture_open_fingers",                                 \
      "finger count for the swipe gesture that opens the overview", 3)                             \
    X(CIntValue, INTEGER, PGESTUREDISTANCE, "gesture_open_distance",                               \
      "upward swipe distance needed to open the overview", 60)                                     \
    X(CStringValue, STRING, PKEYSLEFT, "keys_left", "window grid left keys", "a,h,left")           \
    X(CStringValue, STRING, PKEYSRIGHT, "keys_right", "window grid right keys", "d,l,right")       \
    X(CStringValue, STRING, PKEYSUP, "keys_up", "window grid up keys", "w,k,up")                   \
    X(CStringValue, STRING, PKEYSDOWN, "keys_down", "window grid down keys", "s,j,down")           \
    X(CStringValue, STRING, PKEYSGO, "keys_go", "legacy default action keys",                      \
      "return,enter,space,g,f")                                                                    \
    X(CStringValue, STRING, PKEYSDEFAULTACTION, "keys_default_action", "default action keys", "")  \
    X(CStringValue, STRING, PKEYSBRING, "keys_bring", "bring keys", "b,shift+return,shift+space")  \
    X(CStringValue, STRING, PKEYSBRINGREPLACE, "keys_bring_replace", "bring replace keys",         \
      "shift+b")                                                                                   \
    X(CStringValue, STRING, PKEYSCLOSE, "keys_close", "close keys", "escape,q")                    \
    X(CStringValue, STRING, PKEYSFILTERTOGGLE, "keys_filter_toggle", "filter mode toggle keys",    \
      "/")                                                                                         \
    X(CStringValue, STRING, PKEYSFILTERCLOSE, "keys_filter_close", "filter mode exit keys",        \
      "escape")                                                                                    \
    X(CStringValue, STRING, PKEYSFILTERBRING, "keys_filter_bring", "filter mode bring keys", "")   \
    X(CStringValue, STRING, PKEYSFILTERBRINGREPLACE, "keys_filter_bring_replace",                  \
      "filter mode bring replace keys", "")                                                        \
    X(CStringValue, STRING, PKEYSFILTERLEFT, "keys_filter_left", "filter mode left keys",          \
      "left,super+a")                                                                              \
    X(CStringValue, STRING, PKEYSFILTERRIGHT, "keys_filter_right", "filter mode right keys",       \
      "right,super+d")                                                                             \
    X(CStringValue, STRING, PKEYSFILTERUP, "keys_filter_up", "filter mode up keys", "up,super+w")  \
    X(CStringValue, STRING, PKEYSFILTERDOWN, "keys_filter_down", "filter mode down keys",          \
      "down,super+s")                                                                              \
    X(CStringValue, STRING, PKEYSFILTERCLEAR, "keys_filter_clear", "filter mode clear keys", "")   \
    X(CStringValue, STRING, PKEYSTAPELEFT, "keys_tape_left", "workspace tape left keys", "")       \
    X(CStringValue, STRING, PKEYSTAPERIGHT, "keys_tape_right", "workspace tape right keys", "")    \
    X(CStringValue, STRING, PKEYSTOGGLEFOCUS, "keys_toggle_focus", "switch between grid and tape", \
      "tab,shift+tab")                                                                             \
    X(CIntValue, INTEGER, PSHOWWINDOWTEXT, "show_window_text",                                     \
      "show window title and class labels", 1)                                                     \
    X(CStringValue, STRING, PWINDOWTEXTFONT, "window_text_font", "window text font", "Sans")       \
    X(CIntValue, INTEGER, PWINDOWTEXTSIZE, "window_text_size", "window text size", 14)             \
    X(CColorValue, INTEGER, PWINDOWTEXTCOLOR, "window_text_color", "window text color",            \
      0xFFFFFFFF)                                                                                  \
    X(CColorValue, INTEGER, PWINDOWTEXTBACKPLATE, "window_text_backplate_col",                     \
      "window text backplate color", 0x99000000)                                                   \
    X(CIntValue, INTEGER, PWINDOWTEXTPADDING, "window_text_padding", "window text padding", 6)     \
    X(CStringValue, STRING, PANIMATION, "animation", "none, fade, fade_scale or workspace_zoom",   \
      "fade_scale")                                                                                \
    X(CIntValue, INTEGER, PANIMATIONINMS, "animation_in_ms",                                       \
      "overview open animation duration in milliseconds", 180)                                     \
    X(CIntValue, INTEGER, PANIMATIONOUTMS, "animation_out_ms",                                     \
      "overview close animation duration in milliseconds", 140)                                    \
    X(CFloatValue, FLOAT, PANIMATIONSCALE, "animation_scale", "overview fade_scale start scale",   \
      0.96F)

namespace HyproConfig {
#define HYPRO_DECLARE_SETTING(factory, valueType, name, key, description, initial)                 \
    inline constexpr auto                         name##Default = initial;                         \
    inline const CConfigValue<Config::valueType>& name() {                                         \
        static const CConfigValue<Config::valueType> value("plugin:hyproverview:" key);            \
        return value;                                                                              \
    }
    HYPRO_SETTINGS(HYPRO_DECLARE_SETTING)
#undef HYPRO_DECLARE_SETTING
}
