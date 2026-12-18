#include "render.hpp"

#include <dlfcn.h>

#include <cmath>
#include <optional>
#include <utility>

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/animation/WorkspaceAnimationController.hpp>
#include <hyprland/src/config/ConfigValue.hpp>
#include <hyprland/src/debug/Overlay.hpp>
#include <hyprland/src/debug/log/Logger.hpp>
#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/desktop/view/LayerSurface.hpp>
#include <hyprland/src/desktop/view/View.hpp>
#include <hyprland/src/desktop/view/WLSurface.hpp>
#include <hyprland/src/desktop/view/window/Window.hpp>
#include <hyprland/src/protocols/core/Compositor.hpp>
#include <hyprland/src/desktop/view/types/Geometric.hpp>
#include <hyprland/src/desktop/view/window/WindowEffectsController.hpp>
#include <hyprland/src/desktop/view/window/WindowPresentation.hpp>
#include <hyprland/src/helpers/math/Math.hpp>
#include <hyprland/src/helpers/time/Time.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/state/MonitorState.hpp>
#include <hyprland/src/plugins/HookSystem.hpp>
#include <hyprland/src/render/Context.hpp>
#include <hyprland/src/render/OpenGL.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/render/WindowRenderPresentation.hpp>
#include <hyprland/src/render/scene/SceneSelection.hpp>
#include <hyprland/src/render/pass/PassElement.hpp>
#include <hyprland/src/render/pass/RendererHintsPassElement.hpp>
#include <hyprland/src/render/pass/SurfacePassElement.hpp>
#include <hyprland/src/render/pass/TexPassElement.hpp>
#include <hyprland/src/workspace/HLWorkspace.hpp>
#include <hyprland/protocols/wlr-layer-shell-unstable-v1.hpp>
#include <hyprutils/math/Box.hpp>
#include <hyprutils/math/Vector2D.hpp>

#include "../globals.hpp"
#include "../overview/OverviewController.hpp"

using namespace Render;

namespace {
    constexpr const char* RENDER_CONTEXT_PASS_NAME = "HyproRenderContextPassElement";

    using render_workspace_t = void (*)(void* thisptr, CRenderContext& ctx, PHLMONITOR pMonitor,
                                        PHLWORKSPACE pWorkspace, const Time::steady_tp& now,
                                        const CBox& geometry);
    using render_window_t    = void (*)(void* thisptr, CRenderContext& ctx, PHLWINDOW pWindow,
                                        PHLMONITOR                       pMonitor,
                                        const SWindowRenderPresentation& presentation,
                                        const Time::steady_tp& time, bool decorate,
                                        eRenderPassMode mode, bool ignorePosition, bool standalone);
    using render_texture_t = void (*)(void* thisptr, CRenderContext& ctx, SP<Render::ITexture> tex,
                                      const CBox&                                     box,
                                      Render::GL::CHyprOpenGLImpl::STextureRenderData data);
    using render_border_t  = void (*)(void* thisptr, CRenderContext& ctx, const CBox& box,
                                      const Config::CGradientValueData&              grad,
                                      Render::GL::CHyprOpenGLImpl::SBorderRenderData data);
    using render_border2_t = void (*)(void* thisptr, CRenderContext& ctx, const CBox& box,
                                      const Config::CGradientValueData& grad1,
                                      const Config::CGradientValueData& grad2, float lerp,
                                      Render::GL::CHyprOpenGLImpl::SBorderRenderData data);
    using blur_optimizations_t   = bool (*)(void* thisptr, CRenderContext& ctx, PHLLS pLayer,
                                            PHLWINDOW pWindow);
    using should_render_window_t = bool (*)(void* thisptr, PHLWINDOW pWindow, PHLMONITOR pMonitor);
    using is_solitary_blocked_t  = uint32_t (*)(void* thisptr, bool full);
    using render_monitor_background_t = void (*)(void* thisptr, CRenderContext& ctx,
                                                 PHLMONITOR monitor, const Time::steady_tp& time,
                                                 PHLWORKSPACE workspace, eSceneMode mode);
    using render_all_clients_t = void (*)(void* thisptr, CRenderContext& ctx, PHLMONITOR monitor,
                                          PHLWORKSPACE workspace, const Time::steady_tp& time,
                                          eSceneMode mode, const Vector2D& translate,
                                          const float& scale);
    using damage_surface_t     = void (*)(void* thisptr, SP<CWLSurfaceResource> pSurface, double x,
                                          double y, double scale);
    using surface_opaque_region_t = CRegion (*)(void* thisptr, CRenderContext& ctx);
    using debug_overlay_draw_t    = void (*)(void* thisptr, CRenderContext& ctx);

    CFunctionHook*         g_renderWorkspaceHook     = nullptr;
    CFunctionHook*         g_renderTextureHook       = nullptr;
    CFunctionHook*         g_renderBorderHook        = nullptr;
    CFunctionHook*         g_renderBorder2Hook       = nullptr;
    CFunctionHook*         g_blurOptimizationsHook   = nullptr;
    CFunctionHook*         g_shouldRenderWindowHook  = nullptr;
    CFunctionHook*         g_isSolitaryBlockedHook   = nullptr;
    CFunctionHook*         g_damageSurfaceHook       = nullptr;
    CFunctionHook*         g_surfaceOpaqueRegionHook = nullptr;
    CFunctionHook*         g_debugOverlayDrawHook    = nullptr;
    void*                  g_renderWindow            = nullptr;
    bool                   g_hooksInitialized        = false;

    OverviewRenderCallback g_overviewRenderCallback;
    PHLWORKSPACE           g_workspaceRenderFilter;

    // Set by the context marker pass element around scaled overview content.
    bool                g_overviewScaledRender = false;
    std::optional<CBox> g_overviewScaledClip;
    float               g_overviewScaledAlpha = 1.F;

    class CHyproRenderContextPassElement : public IPassElement {
      public:
        CHyproRenderContextPassElement(bool active, std::optional<CBox> clip, float alpha) :
            m_active(active), m_clip(std::move(clip)), m_alpha(alpha) {}

        std::vector<UP<IPassElement>> draw(CRenderContext& ctx) override {
            g_overviewScaledRender = m_active;
            g_overviewScaledClip   = m_active ? m_clip : std::nullopt;
            g_overviewScaledAlpha  = m_active ? m_alpha : 1.F;
            // Preview draws must not consume frame callbacks or presentation feedback
            // for surfaces that the normal scene already handles.
            ctx.m_blockSurfaceFeedback = m_active;
            return {};
        }

        bool needsLiveBlur(CRenderContext&) override {
            return false;
        }

        bool needsPrecomputeBlur(CRenderContext&) override {
            return false;
        }

        bool undiscardable(CRenderContext&) override {
            return true;
        }

        const char* passName() override {
            return RENDER_CONTEXT_PASS_NAME;
        }

        ePassElementType type() override {
            return EK_CUSTOM;
        }

      private:
        bool                m_active = false;
        std::optional<CBox> m_clip;
        float               m_alpha = 1.F;
    };

    void addOverviewRenderContext(CRenderContext& ctx, bool active,
                                  std::optional<CBox> clip = std::nullopt, float alpha = 1.F) {
        IHyprRenderer::addPassElement(
            ctx, makeUnique<CHyproRenderContextPassElement>(active, std::move(clip), alpha));
    }

    bool renderModifScaled(CRenderContext& ctx) {
        auto& renderModif = ctx.m_data.renderModif;
        return renderModif.enabled && !renderModif.modifs.empty();
    }

    // True only between the explicit context markers emitted around our scaled window or
    // workspace pass elements. Native renderModif paths remain on Hyprland's normal path.
    bool overviewScaledRenderActive(CRenderContext& ctx) {
        return g_overviewScaledRender && renderModifScaled(ctx);
    }

    // Hyprland applies the active renderModif to a texture quad, but not to the regions it
    // derives the per-surface scissor from. Drop the clip regions and scissor to the whole
    // monitor so scaled surfaces are never clipped at tile edges.
    void hookRenderTexture(void* thisptr, CRenderContext& ctx, SP<Render::ITexture> tex,
                           const CBox& box, Render::GL::CHyprOpenGLImpl::STextureRenderData data) {
        auto& renderData  = ctx.m_data;
        auto& renderModif = renderData.renderModif;

        if (!overviewScaledRenderActive(ctx) || renderData.pMonitor == nullptr) {
            ((render_texture_t)g_renderTextureHook->m_original)(thisptr, ctx, tex, box, data);
            return;
        }

        CRegion fullDamage;
        fullDamage      = CBox{0, 0, renderData.pMonitor->m_transformedSize.x,
                               renderData.pMonitor->m_transformedSize.y};
        data.damage     = &fullDamage;
        data.clipRegion = {};
        data.a *= g_overviewScaledAlpha;
        const CBox savedClipBox = renderData.clipBox;
        renderData.clipBox      = g_overviewScaledClip.value_or(CBox{});

        if (data.blur) {
            // The blur backdrop derives both its quad position and its sample UVs from
            // `box`, but Hyprland only applies the renderModif to the quad. Pre-bake the
            // transform into the box and disable the renderModif while calling through.
            CBox tbox = box;
            renderModif.applyToBox(tbox);
            const auto savedModif = renderModif;
            renderModif.enabled   = false;
            ((render_texture_t)g_renderTextureHook->m_original)(thisptr, ctx, tex, tbox, data);
            renderModif = savedModif;
        } else {
            ((render_texture_t)g_renderTextureHook->m_original)(thisptr, ctx, tex, box, data);
        }

        renderData.clipBox = savedClipBox;
    }

    template <typename Fn>
    void renderBorderScaled(CRenderContext& ctx, CBox& box,
                            Render::GL::CHyprOpenGLImpl::SBorderRenderData& data,
                            Fn&&                                            callOriginal) {
        auto& renderModif = ctx.m_data.renderModif;
        if (!overviewScaledRenderActive(ctx)) {
            callOriginal();
            return;
        }
        renderModif.applyToBox(box);
        data.borderSize       = std::round(data.borderSize * renderModif.combinedScale());
        const auto savedModif = renderModif;
        renderModif.enabled   = false;
        callOriginal();
        renderModif = savedModif;
    }

    void hookRenderBorder(void* thisptr, CRenderContext& ctx, const CBox& box,
                          const Config::CGradientValueData&              grad,
                          Render::GL::CHyprOpenGLImpl::SBorderRenderData data) {
        CBox tbox = box;
        renderBorderScaled(ctx, tbox, data, [&] {
            ((render_border_t)g_renderBorderHook->m_original)(thisptr, ctx, tbox, grad, data);
        });
    }

    void hookRenderBorder2(void* thisptr, CRenderContext& ctx, const CBox& box,
                           const Config::CGradientValueData& grad1,
                           const Config::CGradientValueData& grad2, float lerp,
                           Render::GL::CHyprOpenGLImpl::SBorderRenderData data) {
        CBox tbox = box;
        renderBorderScaled(ctx, tbox, data, [&] {
            ((render_border2_t)g_renderBorder2Hook->m_original)(thisptr, ctx, tbox, grad1, grad2,
                                                                lerp, data);
        });
    }

    // The optimized blur path samples the precomputed monitor blur framebuffer, which holds
    // the pre-overview desktop and is sampled at the wrong place once tiles are scaled.
    bool hookBlurOptimizations(void* thisptr, CRenderContext& ctx, PHLLS pLayer,
                               PHLWINDOW pWindow) {
        if (overviewScaledRenderActive(ctx))
            return false;
        return ((blur_optimizations_t)g_blurOptimizationsHook->m_original)(thisptr, ctx, pLayer,
                                                                           pWindow);
    }

    void hookRenderWorkspace(void* thisptr, CRenderContext& ctx, PHLMONITOR monitor,
                             PHLWORKSPACE workspace, const Time::steady_tp& now,
                             const CBox& geometry) {
        if (overviewActiveForMonitor(monitor) && g_overviewRenderCallback) {
            g_overviewRenderCallback(ctx, monitor, workspace, now, geometry);
            return;
        }
        ((render_workspace_t)g_renderWorkspaceHook->m_original)(thisptr, ctx, monitor, workspace,
                                                                now, geometry);
    }

    bool hookShouldRenderWindow(void* thisptr, PHLWINDOW window, PHLMONITOR monitor) {
        const bool ORIGINAL = ((should_render_window_t)g_shouldRenderWindowHook->m_original)(
            thisptr, window, monitor);
        if (!overviewActiveForMonitor(monitor) || !window)
            return ORIGINAL;

        if (g_workspaceRenderFilter != nullptr) {
            const bool PINNED = sc<bool>(window->m_state & Desktop::View::WINDOW_STATE_PINNED);
            if (!PINNED && window->m_workspace != g_workspaceRenderFilter)
                return false;
        }

        return ORIGINAL;
    }

    // A solitary client enables direct scanout and skips renderWorkspace, so never report
    // the overview monitor as solitary-blocked while it is active.
    uint32_t hookIsSolitaryBlocked(void* thisptr, bool full) {
        const auto*      monitorObj = static_cast<Monitor::CMonitor*>(thisptr);
        const PHLMONITOR monitor    = monitorObj ? monitorObj->m_self.lock() : nullptr;
        if (monitor != nullptr && overviewActiveForMonitor(monitor))
            return Monitor::CMonitor::SC_UNKNOWN;
        return ((is_solitary_blocked_t)g_isSolitaryBlockedHook->m_original)(thisptr, full);
    }

    // All-monitors and live tape previews show every workspace on every output. Surface
    // damage only reaches the owning monitor, so propagate content updates to every view.
    void hookDamageSurface(void* thisptr, SP<CWLSurfaceResource> surface, double x, double y,
                           double scale) {
        ((damage_surface_t)g_damageSurfaceHook->m_original)(thisptr, surface, x, y, scale);
        if (!surface || !overviewActive())
            return;

        const auto WLSURFACE = Desktop::View::CWLSurface::fromResource(surface);
        const auto VIEW      = WLSURFACE ? WLSURFACE->view() : nullptr;
        const auto TYPE      = VIEW ? VIEW->type() : Desktop::View::VIEW_TYPE_LAYER_SURFACE;
        if (TYPE != Desktop::View::VIEW_TYPE_WINDOW &&
            TYPE != Desktop::View::VIEW_TYPE_SUBSURFACE && TYPE != Desktop::View::VIEW_TYPE_POPUP)
            return;

        Overview::controller().damageAll();
    }

    // Scaled previews are drawn through a renderModif, but Hyprland derives opaque
    // regions from the untransformed window box. Treat window surfaces as non-opaque
    // while an overview is active so the overlay wallpaper/background remains intact.
    CRegion hookSurfaceOpaqueRegion(void* thisptr, CRenderContext& ctx) {
        const auto* ELEMENT = static_cast<const CSurfacePassElement*>(thisptr);
        const auto  MONITOR = ctx.m_data.pMonitor.lock();
        if (ELEMENT && ELEMENT->m_data.pWindow && MONITOR && overviewActiveForMonitor(MONITOR))
            return {};
        return ((surface_opaque_region_t)g_surfaceOpaqueRegionHook->m_original)(thisptr, ctx);
    }

    // Hyprland draws its debug overlay before RENDER_LAST_MOMENT, where the overview
    // draws over it. Suppress that pass and draw the overlay again after the overview.
    void hookDebugOverlayDraw(void* thisptr, CRenderContext& ctx) {
        const auto MONITOR = ctx.m_data.pMonitor.lock();
        if (MONITOR && overviewActiveForMonitor(MONITOR))
            return;
        ((debug_overlay_draw_t)g_debugOverlayDrawHook->m_original)(thisptr, ctx);
    }

    void releaseHook(CFunctionHook*& hook) {
        if (!hook)
            return;
        hook->unhook();
        HyprlandAPI::removeFunctionHook(PHANDLE, hook);
        hook = nullptr;
    }

    void releaseHooks() {
        releaseHook(g_renderWorkspaceHook);
        releaseHook(g_renderTextureHook);
        releaseHook(g_renderBorderHook);
        releaseHook(g_renderBorder2Hook);
        releaseHook(g_blurOptimizationsHook);
        releaseHook(g_shouldRenderWindowHook);
        releaseHook(g_isSolitaryBlockedHook);
        releaseHook(g_damageSurfaceHook);
        releaseHook(g_surfaceOpaqueRegionHook);
        releaseHook(g_debugOverlayDrawHook);
        g_renderWindow         = nullptr;
        g_hooksInitialized     = false;
        g_overviewScaledRender = false;
        g_overviewScaledClip.reset();
        g_overviewScaledAlpha   = 1.F;
        g_workspaceRenderFilter = nullptr;
    }

    void* resolveSymbol(const std::string& signature) {
        // Prefer the dynamic symbol table directly: Hyprland's findFunctionsByName
        // canonicalizes /proc/self/exe, which fails for long-lived sessions whose
        // executable was replaced by an update while the compositor kept running.
        if (void* sym = dlsym(RTLD_DEFAULT, signature.c_str()))
            return sym;

        try {
            const auto MATCHES = HyprlandAPI::findFunctionsByName(PHANDLE, signature);
            if (!MATCHES.empty())
                return MATCHES[0].address;
        } catch (...) { ; }
        return nullptr;
    }

    bool hookSymbol(const char* label, const char* signature, void* destination,
                    CFunctionHook*& hook) {
        void* const ADDRESS = resolveSymbol(signature);
        if (!ADDRESS) {
            LOG(Log::ERR, "[hyproverview] required render symbol not found: {}", label);
            return false;
        }

        hook = HyprlandAPI::createFunctionHook(PHANDLE, ADDRESS, destination);
        if (!hook) {
            LOG(Log::ERR, "[hyproverview] failed to create render hook: {}", label);
            return false;
        }

        if (!hook->hook()) {
            LOG(Log::ERR, "[hyproverview] failed to enable render hook: {}", label);
            releaseHook(hook);
            return false;
        }

        LOG(Log::DEBUG, "[hyproverview] installed render hook {} ({})", label, signature);
        return true;
    }
}

void render_window_at_box(CRenderContext& ctx, PHLWINDOW window, PHLMONITOR monitor,
                          const Time::steady_tp& time, CBox box, float alpha,
                          std::optional<CBox> clipPx) {
    if (!window || !window->mapped() || !monitor || box.empty() || !g_renderWindow)
        return;

    auto& renderer = Render::renderer();
    if (!renderer)
        return;

    auto WINDOW_SIZE = window->size(Desktop::View::IGeometric::GEOMETRIC_GOAL);
    if (WINDOW_SIZE.x <= 1.0 || WINDOW_SIZE.y <= 1.0)
        WINDOW_SIZE = window->sizeAnimation()->value();
    if (WINDOW_SIZE.x <= 0 || WINDOW_SIZE.y <= 0)
        return;

    box.x -= monitor->m_position.x;
    box.y -= monitor->m_position.y;

    // A transformed pass uses the real window position. Sample its main
    // surface instead of resetting live effects on the owning monitor.
    if (window->effects().hasActiveTransformers()) {
        const auto surface  = window->wlSurface();
        const auto resource = surface ? surface->resource() : nullptr;
        if (!resource || !resource->m_current.texture)
            return;
        CTexPassElement::SRenderData data;
        data.tex     = resource->m_current.texture;
        data.box     = box.copy().scale(monitor->m_scale).round();
        data.clipBox = clipPx.value_or(data.box);
        data.a       = alpha;
        IHyprRenderer::addPassElement(ctx, makeUnique<CTexPassElement>(std::move(data)));
        return;
    }

    const auto     PRESENTATION = window->presentation().renderPresentation();
    const float    SCALE        = box.w / WINDOW_SIZE.x;
    const Vector2D TRANSFORM = (box.pos() / SCALE - PRESENTATION.floatingOffset) * monitor->m_scale;

    const CBox     CLIP = clipPx ? clipPx->copy().round() :
                                   CBox{box.pos(), box.size()}.scale(monitor->m_scale).round();
    addOverviewRenderContext(ctx, true, CLIP, alpha);

    SRenderModifData data{};
    data.modifs.push_back({SRenderModifData::eRenderModifType::RMOD_TYPE_TRANSLATE, TRANSFORM});
    data.modifs.push_back({SRenderModifData::eRenderModifType::RMOD_TYPE_SCALE, SCALE});
    IHyprRenderer::addPassElement(
        ctx, makeUnique<CRendererHintsPassElement>(CRendererHintsPassElement::SData{data}));

    ((render_window_t)g_renderWindow)(renderer.get(), ctx, window, monitor, PRESENTATION, time,
                                      true, RENDER_PASS_MAIN, true, true);

    IHyprRenderer::addPassElement(ctx,
                                  makeUnique<CRendererHintsPassElement>(
                                      CRendererHintsPassElement::SData{SRenderModifData{}}));
    addOverviewRenderContext(ctx, false);
}

void render_workspace_at_box(CRenderContext& ctx, PHLMONITOR monitor, PHLWORKSPACE workspace,
                             const Time::steady_tp& time, CBox box) {
    if (!monitor || box.empty() || !g_renderWorkspaceHook || !g_renderWorkspaceHook->m_original ||
        !Render::renderer())
        return;

    // A stale slot can name a workspace another monitor now owns; swapping it in here
    // would rewrite that monitor's live workspace state.
    if (workspace != nullptr && workspace->m_monitor != monitor)
        workspace = nullptr;

    if (monitor->m_transformedSize.x <= 0)
        return;

    // renderWorkspace derives scale = box.w / transformedSize and translate = box.pos,
    // applying translate before scale, so pre-divide the position by the scale.
    const float WS_SCALE = box.w / monitor->m_transformedSize.x;
    if (WS_SCALE <= 0.F)
        return;
    CBox               renderBox = {box.pos() / WS_SCALE, box.size()};

    const PHLWORKSPACE previousActive = monitor->m_activeWorkspace;
    const PHLWORKSPACE previousFilter = g_workspaceRenderFilter;
    bool               madeVisible    = false;

    if (workspace != nullptr) {
        monitor->m_activeWorkspace = workspace;
        g_workspaceRenderFilter    = workspace;
        if (!workspace->visible()) {
            Animation::Workspace::startAnimation(workspace, Animation::Workspace::ANIMATION_TYPE_IN,
                                                 false, true);
            workspace->setVisible(true);
            madeVisible = true;
        }
    }

    addOverviewRenderContext(ctx, true);
    ((render_workspace_t)g_renderWorkspaceHook->m_original)(Render::renderer().get(), ctx, monitor,
                                                            workspace, time, renderBox);
    addOverviewRenderContext(ctx, false);

    g_workspaceRenderFilter = previousFilter;
    if (workspace != nullptr) {
        if (madeVisible) {
            Animation::Workspace::startAnimation(
                workspace, Animation::Workspace::ANIMATION_TYPE_OUT, false, true);
            workspace->setVisible(false);
        }
        monitor->m_activeWorkspace = previousActive;
    }
}

static void render_monitor_wallpaper_at_box(CRenderContext& ctx, PHLMONITOR monitor,
                                            const CBox& box, float alpha) {
    if (!monitor || box.empty())
        return;

    for (const auto& ref : monitor->m_layerSurfaceLayers[ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND]) {
        const auto LAYER = ref.lock();
        if (!LAYER || !LAYER->mapped())
            continue;
        const auto SURFACE = LAYER->wlSurface();
        if (!SURFACE)
            continue;
        const auto RESOURCE = SURFACE->resource();
        if (!RESOURCE || !RESOURCE->m_current.texture)
            continue;

        CTexPassElement::SRenderData data;
        data.tex     = RESOURCE->m_current.texture;
        data.box     = box;
        data.clipBox = box;
        data.a       = alpha;
        IHyprRenderer::addPassElement(ctx, makeUnique<CTexPassElement>(std::move(data)));
    }
}

// Draw monitor shell layers (bars, docks) scaled into a workspace thumbnail. Layer
// surfaces belong to the monitor rather than the workspace, so every thumbnail of a
// workspace on that monitor shows the monitor's current bar contents.
static void render_monitor_layers_at_box(CRenderContext& ctx, PHLMONITOR monitor, const CBox& box,
                                         float alpha, uint32_t layerIndex) {
    if (!monitor || box.empty() || monitor->m_size.x <= 1.0 || monitor->m_size.y <= 1.0 ||
        layerIndex >= monitor->m_layerSurfaceLayers.size())
        return;

    for (const auto& ref : monitor->m_layerSurfaceLayers[layerIndex]) {
        const auto LAYER = ref.lock();
        if (!LAYER || !LAYER->mapped() || (LAYER->m_flags & Desktop::View::LAYER_FLAG_DEAD))
            continue;
        const auto SURFACE = LAYER->wlSurface();
        if (!SURFACE)
            continue;
        const auto RESOURCE = SURFACE->resource();
        if (!RESOURCE || !RESOURCE->m_current.texture)
            continue;

        const CBox& GEOMETRY = LAYER->m_geometry;
        if (GEOMETRY.w <= 1.0 || GEOMETRY.h <= 1.0)
            continue;

        const double NX = (GEOMETRY.x - monitor->m_position.x) / monitor->m_size.x;
        const double NY = (GEOMETRY.y - monitor->m_position.y) / monitor->m_size.y;
        const double NW = GEOMETRY.w / monitor->m_size.x;
        const double NH = GEOMETRY.h / monitor->m_size.y;
        if (NX + NW <= 0.0 || NY + NH <= 0.0 || NX >= 1.0 || NY >= 1.0)
            continue;

        const CBox LAYER_BOX{
            box.x + NX * box.w,
            box.y + NY * box.h,
            NW * box.w,
            NH * box.h,
        };
        if (LAYER_BOX.w <= 0 || LAYER_BOX.h <= 0)
            continue;

        CTexPassElement::SRenderData data;
        data.tex     = RESOURCE->m_current.texture;
        data.box     = LAYER_BOX;
        data.clipBox = box;
        data.a       = alpha * LAYER->alpha().getTotal();
        IHyprRenderer::addPassElement(ctx, makeUnique<CTexPassElement>(std::move(data)));
    }
}

void render_workspace_windows_at_box(CRenderContext& ctx, PHLMONITOR monitor,
                                     PHLWORKSPACE workspace, const Time::steady_tp& time, CBox box,
                                     float alpha, std::span<const PHLWINDOW> windows) {
    if (!monitor || !workspace || box.empty() || !Render::renderer())
        return;
    const auto SOURCE = workspace->m_monitor.lock();
    if (!SOURCE || SOURCE->m_size.x <= 1.0 || SOURCE->m_size.y <= 1.0)
        return;

    // Fit the source's logical viewport into the destination's pixel tile.
    const double scale = std::min(box.w / SOURCE->m_size.x, box.h / SOURCE->m_size.y);
    const auto   size  = SOURCE->m_size * scale;
    box                = CBox{box.pos() + (box.size() - size) / 2.0, size};
    // Draw the monitor's wallpaper/background layer scaled into the thumbnail first,
    // so empty workspaces (and uncovered areas) show wallpaper instead of transparency.
    render_monitor_wallpaper_at_box(ctx, SOURCE, box, alpha);
    render_monitor_layers_at_box(ctx, SOURCE, box, alpha, ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM);

    // Compose the thumbnail from each window's goal geometry instead of rendering
    // the live workspace scene, so layout animations do not make thumbnails flicker.
    const auto DRAW_WINDOWS = [&](bool floating) {
        for (const auto& window : windows) {
            if (!window || !window->mapped() || window->isHidden())
                continue;
            if (window->m_workspace != workspace)
                continue;
            if (window->isFloating() != floating)
                continue;

            CBox WB = window->geometricBox(Desktop::View::IGeometric::GEOMETRIC_GOAL);
            if (WB.w <= 1.0 || WB.h <= 1.0)
                WB = window->geometricBox(Desktop::View::IGeometric::GEOMETRIC_CURRENT);
            if (WB.w <= 1.0 || WB.h <= 1.0)
                continue;

            const double NX = (WB.x - SOURCE->m_position.x) / SOURCE->m_size.x;
            const double NY = (WB.y - SOURCE->m_position.y) / SOURCE->m_size.y;
            const double NW = WB.w / SOURCE->m_size.x;
            const double NH = WB.h / SOURCE->m_size.y;
            if (NX + NW <= 0.0 || NY + NH <= 0.0 || NX >= 1.0 || NY >= 1.0)
                continue;

            CBox targetPx{
                box.x + NX * box.w,
                box.y + NY * box.h,
                NW * box.w,
                NH * box.h,
            };
            if (targetPx.w <= 0 || targetPx.h <= 0)
                continue;

            const CBox targetLogical =
                targetPx.copy().scale(1.0 / monitor->m_scale).translate(monitor->m_position);
            render_window_at_box(ctx, window, monitor, time, targetLogical, alpha, box);
        }
    };

    DRAW_WINDOWS(false);
    DRAW_WINDOWS(true);
    render_monitor_layers_at_box(ctx, SOURCE, box, alpha, ZWLR_LAYER_SHELL_V1_LAYER_TOP);
}

void render_monitor_background(CRenderContext& ctx, PHLMONITOR monitor, const Time::steady_tp& time,
                               PHLWORKSPACE workspace) {
    if (!monitor || !Render::renderer())
        return;

    static void* fn = nullptr;
    if (!fn)
        fn = resolveSymbol(
            "_ZN6Render13IHyprRenderer23renderMonitorBackgroundERNS_14CRenderContextEN9Hyprutils6"
            "Memory14CSharedPointerIN7Monitor8CMonitorEEERKNSt6chrono10time_pointINS9_3_V212steady_"
            "clockENS9_8durationIlSt5ratioILl1ELl1000000000EEEEEENS5_IN9Workspace12CHLWorkspaceEEE"
            "NS_10eSceneModeE");
    if (!fn)
        return;

    ((render_monitor_background_t)fn)(Render::renderer().get(), ctx, monitor, time, workspace,
                                      eSceneMode::MONITOR);
}

bool initializeRenderHooks() {
    if (g_hooksInitialized)
        return true;

    releaseHooks();

    g_renderWindow = resolveSymbol(
        "_ZN6Render13IHyprRenderer12renderWindowERNS_14CRenderContextEN9Hyprutils6Memory14CSharedPo"
        "interIN7Desktop4View7CWindowEEENS5_IN7Monitor8CMonitorEEERKNS_25SWindowRenderPresentationE"
        "RKNSt6chrono10time_pointINSG_3_V212steady_clockENSG_8durationIlSt5ratioILl1ELl1000000000EE"
        "EEEEbNS_15eRenderPassModeEbb");
    if (!g_renderWindow) {
        LOG(Log::ERR, "[hyproverview] required render symbol not found: renderWindow");
        return false;
    }

    // renderWorkspace is overloaded; hook the monitor/geometry variant.
    const bool OK_WS = hookSymbol(
        "renderWorkspace",
        "_ZN6Render13IHyprRenderer15renderWorkspaceERNS_14CRenderContextEN9Hyprutils6Memory14CSha"
        "redPointerIN7Monitor8CMonitorEEENS5_IN9Workspace12CHLWorkspaceEEERKNSt6chrono10time_poin"
        "tINSC_3_V212steady_clockENSC_8durationIlSt5ratioILl1ELl1000000000EEEEEERKNS3_4Math4CBoxE",
        (void*)&hookRenderWorkspace, g_renderWorkspaceHook);
    if (!OK_WS) {
        releaseHooks();
        return false;
    }

    // Specific renderTexture overload taking STextureRenderData.
    if (!hookSymbol("renderTexture",
                    "_ZN6Render2GL15CHyprOpenGLImpl13renderTextureERNS_"
                    "14CRenderContextEN9Hyprutils6Memory14CS"
                    "haredPointerINS_8ITextureEEERKNS4_4Math4CBoxENS1_18STextureRenderDataE",
                    (void*)&hookRenderTexture, g_renderTextureHook)) {
        releaseHooks();
        return false;
    }

    if (!hookSymbol("renderBorder",
                    "_ZN6Render2GL15CHyprOpenGLImpl12renderBorderERNS_"
                    "14CRenderContextERKN9Hyprutils4Math4CBox"
                    "ERKN6Config18CGradientValueDataENS1_17SBorderRenderDataE",
                    (void*)&hookRenderBorder, g_renderBorderHook)) {
        releaseHooks();
        return false;
    }

    if (!hookSymbol("renderBorder (lerp)",
                    "_ZN6Render2GL15CHyprOpenGLImpl12renderBorderERNS_"
                    "14CRenderContextERKN9Hyprutils4Math4CBox"
                    "ERKN6Config18CGradientValueDataESC_fNS1_17SBorderRenderDataE",
                    (void*)&hookRenderBorder2, g_renderBorder2Hook)) {
        releaseHooks();
        return false;
    }

    if (!hookSymbol("shouldUseNewBlurOptimizations",
                    "_ZN6Render13IHyprRenderer29shouldUseNewBlurOptimizationsERNS_"
                    "14CRenderContextEN9Hyprutils"
                    "6Memory14CSharedPointerIN7Desktop4View13CLayerSurfaceEEENS5_INS7_7CWindowEEE",
                    (void*)&hookBlurOptimizations, g_blurOptimizationsHook)) {
        releaseHooks();
        return false;
    }

    if (!hookSymbol("shouldRenderWindow",
                    "_ZN6Render13IHyprRenderer18shouldRenderWindowEN9Hyprutils6Memory14CSharedPoint"
                    "erIN7Desktop"
                    "4View7CWindowEEENS3_IN7Monitor8CMonitorEEE",
                    (void*)&hookShouldRenderWindow, g_shouldRenderWindowHook)) {
        releaseHooks();
        return false;
    }

    if (!hookSymbol("isSolitaryBlocked", "_ZN7Monitor8CMonitor17isSolitaryBlockedEb",
                    (void*)&hookIsSolitaryBlocked, g_isSolitaryBlockedHook)) {
        releaseHooks();
        return false;
    }

    if (!hookSymbol("damageSurface",
                    "_ZN6Render13IHyprRenderer13damageSurfaceEN9Hyprutils6Memory14CSharedPoint"
                    "erI18CWLSurfaceResourceEEddd",
                    (void*)&hookDamageSurface, g_damageSurfaceHook)) {
        releaseHooks();
        return false;
    }

    if (!hookSymbol("SurfacePassElement::opaqueRegion",
                    "_ZN19CSurfacePassElement12opaqueRegionERN6Render14CRenderContextE",
                    (void*)&hookSurfaceOpaqueRegion, g_surfaceOpaqueRegionHook)) {
        releaseHooks();
        return false;
    }

    // The debug overlay symbol is optional; keep working (without redrawing the
    // overlay in front) if Hyprland's ABI does not expose it.
    if (resolveSymbol("_ZN5Debug8COverlay4drawERN6Render14CRenderContextE")) {
        hookSymbol("Debug::COverlay::draw",
                   "_ZN5Debug8COverlay4drawERN6Render14CRenderContextE",
                   (void*)&hookDebugOverlayDraw, g_debugOverlayDrawHook);
    }

    g_hooksInitialized     = true;
    g_overviewScaledRender = false;
    g_overviewScaledClip.reset();
    g_overviewScaledAlpha   = 1.F;
    g_workspaceRenderFilter = nullptr;
    return true;
}

void shutdownRenderHooks() {
    releaseHooks();
    removeRenderPasses();
    g_overviewRenderCallback = {};
}

void setOverviewRenderCallback(OverviewRenderCallback callback) {
    g_overviewRenderCallback = std::move(callback);
}

void render_debug_overlay_after_overview(CRenderContext& ctx) {
    if (!g_debugOverlayDrawHook || !g_debugOverlayDrawHook->m_original)
        return;

    static auto PDEBUGOVERLAY = CConfigValue<Config::BOOL>("debug:overlay");
    if (*PDEBUGOVERLAY == 0)
        return;

    const auto MONITOR = ctx.m_data.pMonitor.lock();
    if (!MONITOR)
        return;
    const auto& MONITORS = State::monitorState()->monitors();
    if (MONITORS.empty() || MONITORS.front() != MONITOR)
        return;

    ((debug_overlay_draw_t)g_debugOverlayDrawHook->m_original)(Debug::overlay().get(), ctx);
}

void removeRenderPasses() {
    auto& renderer = Render::renderer();
    if (!renderer)
        return;

    auto& pass = renderer->context().m_pass;
    pass.removeAllOfType(RENDER_CONTEXT_PASS_NAME);
    pass.removeAllOfType("CHyproPassElement");
    pass.removeAllOfType("HyproPassElement");
}
