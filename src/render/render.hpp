#pragma once

#include <functional>
#include <optional>
#include <span>

#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/helpers/math/Math.hpp>
#include <hyprland/src/helpers/time/Time.hpp>
#include <hyprutils/math/Box.hpp>

namespace Render {
    class CRenderContext;
}

// Render a single window scaled into a global logical box.
void render_window_at_box(Render::CRenderContext& ctx, PHLWINDOW window, PHLMONITOR monitor,
                          const Time::steady_tp& time, CBox box, float alpha = 1.F,
                          std::optional<CBox> clipPx = std::nullopt);

// Render a workspace's contents scaled into a monitor-local box (relative to (0, 0)).
// The workspace is temporarily activated/visible while the original renderWorkspace runs,
// then the previous monitor workspace and visibility state are restored.
void render_workspace_at_box(Render::CRenderContext& ctx, PHLMONITOR monitor,
                             PHLWORKSPACE workspace, const Time::steady_tp& time, CBox box);
// Renders the monitor's wallpaper/background layers without workspace windows.
void render_monitor_background(Render::CRenderContext& ctx, PHLMONITOR monitor,
                               const Time::steady_tp& time, PHLWORKSPACE workspace = nullptr);
// Renders the workspace wallpaper and windows into a monitor-local pixel box.
void render_workspace_windows_at_box(Render::CRenderContext& ctx, PHLMONITOR monitor,
                                     PHLWORKSPACE workspace, const Time::steady_tp& time, CBox box,
                                     float alpha, std::span<const PHLWINDOW> windows);

// Install all function hooks required for scaled rendering. Returns false and logs an
// error if any required symbol is missing or fails to hook, cleaning up partial state.
bool initializeRenderHooks();
void shutdownRenderHooks();

// Used by the renderWorkspace/shouldRenderWindow/isSolitaryBlocked hooks.
bool overviewActive();
bool overviewActiveForMonitor(PHLMONITOR monitor);

// Optional callback used by the renderWorkspace hook to draw the combined overview in
// place of the normal monitor workspace. When unset (or for another monitor) the hook
// passes through to the original renderWorkspace.
using OverviewRenderCallback =
    std::function<void(Render::CRenderContext& ctx, PHLMONITOR monitor, PHLWORKSPACE workspace,
                       const Time::steady_tp& time, const CBox& geometry)>;
void setOverviewRenderCallback(OverviewRenderCallback callback);

// Draw Hyprland's debug overlay after the overview so it stays in front when enabled.
void render_debug_overlay_after_overview(Render::CRenderContext& ctx);

// Remove all render pass elements owned by this plugin from the stored render pass.
void removeRenderPasses();
