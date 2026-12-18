#include "overview.hpp"
#include "config_helpers.hpp"
#include "settings.hpp"
#include <algorithm>
#include <cmath>
#include <hyprland/src/hyprtoolkit/Host.hpp>
#include <hyprland/src/config/shared/complex/ComplexDataTypes.hpp>
#include <hyprland/src/render/Framebuffer.hpp>
#include <hyprland/src/render/OpenGL.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprtoolkit/core/EmbeddedBackend.hpp>
#include <hyprtoolkit/element/Textbox.hpp>
#include <hyprtoolkit/window/EmbeddedSurface.hpp>

using namespace HyproConfig;

namespace {
    constexpr double FILTER_PAD_X = 12.0;
    constexpr double FILTER_PAD_Y = 4.0;

    CHyprColor       withAlpha(CHyprColor color, double alpha) {
        return color.modifyA(static_cast<float>(color.a * std::clamp(alpha, 0.0, 1.0)));
    }
}

struct CCombinedOverview::SFilterBox {
    SP<Hyprtoolkit::IEmbeddedSurface> surface;
    SP<Hyprtoolkit::CTextboxElement>  textbox;
    SP<Render::IFramebuffer>          framebuffer;
    CBox                              box;
    double                            scale   = 0;
    bool                              dirty   = true;
    bool                              hovered = false;
    CHyprSignalListener               frame, damage, destroy;
};

void CCombinedOverview::resetFilterBox() {
    filterGrab = false;
    filterBox.reset();
}

void CCombinedOverview::resetFilterState() {
    resetFilterBox();
    Hypro::discardQuery(filterQuery);
}

double CCombinedOverview::drawFilterBox(Render::CRenderContext& ctx, double scale, float alpha) {
    const auto&  area     = tapeLayout.gridArea;
    const double maxWidth = std::max(0., std::floor(area.w * .72));
    const double width    = std::min(maxWidth, std::clamp(std::floor(area.w * .32), 240., 380.));
    if (width < 120 || area.h < FILTER_HEIGHT + 2 * FILTER_MARGIN || !Toolkit::host() ||
        !Toolkit::host()->backend()) {
        resetFilterBox();
        return 0;
    }

    try {
        if (!filterBox) {
            auto f     = makeShared<SFilterBox>();
            f->surface = Toolkit::host()->backend()->createSurface();
            if (!f->surface)
                return 0;
            f->framebuffer = Render::renderer()->createFB("overview filter");
            // Draw the panel with the overview's renderer and keep only text,
            // selection and the cursor from the toolkit surface.
            using Size                = Hyprtoolkit::CDynamicSize;
            const auto palette        = Toolkit::host()->backend()->getPalette();
            auto       previousBase   = Hyprtoolkit::CHyprColor();
            auto       previousBorder = Hyprtoolkit::CHyprColor();
            if (palette) {
                previousBase                    = palette->m_colors.base;
                previousBorder                  = palette->m_colors.alternateBase;
                palette->m_colors.base          = Hyprtoolkit::CHyprColor(0.F, 0.F, 0.F, 0.F);
                palette->m_colors.alternateBase = palette->m_colors.base;
            }
            try {
                f->textbox =
                    Hyprtoolkit::CTextboxBuilder::begin()
                        ->placeholder("Filter windows")
                        ->defaultText(std::string(filterQuery))
                        ->multiline(false)
                        ->size({Size::HT_SIZE_PERCENT, Size::HT_SIZE_PERCENT, {1, 1}})
                        ->onTextEdited([weak = m_self](auto, const std::string& text) {
                            if (auto view = weak.lock(); view && view->filterMode && !view->closing)
                                view->setFilterQuery(text);
                        })
                        ->commence();
                f->surface->rootElement()->addChild(f->textbox);
                f->surface->keyboardEnter();
                f->textbox->focus();
                f->textbox->setSelection(filterQuery.size(), filterQuery.size());
            } catch (...) {
                if (palette) {
                    palette->m_colors.base          = previousBase;
                    palette->m_colors.alternateBase = previousBorder;
                }
                throw;
            }
            if (palette) {
                palette->m_colors.base          = previousBase;
                palette->m_colors.alternateBase = previousBorder;
            }
            auto invalidate = [this] {
                if (filterBox && !filterBox->dirty) {
                    filterBox->dirty = true;
                    damage();
                }
            };
            f->frame   = f->surface->m_events.frameRequested.listen(invalidate);
            f->damage  = f->surface->m_events.damaged.listen(invalidate);
            f->destroy = Toolkit::host()->m_events.destroy.listen([this] {
                resetFilterBox();
                damage();
            });
            filterBox  = std::move(f);
        }
        auto& f = *filterBox;
        f.box   = {area.middle().x - width / 2, area.y + FILTER_MARGIN, width, FILTER_HEIGHT};
        const CBox surfaceLogical{f.box.x + FILTER_PAD_X, f.box.y + FILTER_PAD_Y,
                                  f.box.w - 2 * FILTER_PAD_X, f.box.h - 2 * FILTER_PAD_Y};
        const auto surfacePixels = surfaceLogical.copy().scale(scale).round();
        const bool resize = f.framebuffer->m_size != surfacePixels.size() || f.scale != scale;
        if (resize) {
            if (!f.framebuffer->alloc(surfacePixels.w, surfacePixels.h)) {
                resetFilterBox();
                return 0;
            }
            f.surface->resize(surfaceLogical.size(), surfacePixels.size(), scale);
            f.scale = scale;
            f.dirty = true;
        }
        if (f.dirty) {
            f.dirty = false;
            Render::GL::CFramebufferBindingGuard guard(Render::renderer()->glBackend());
            f.framebuffer->bind();
            f.surface->render(resize ? 0 : 1);
        }

        CRegion    damageRegion{0, 0, INT16_MAX, INT16_MAX};
        const auto panelPx = f.box.copy().scale(scale).round();
        const int  radius  = std::max(1, static_cast<int>(std::round(8 * scale)));
        const auto background =
            withAlpha(CHyprColor(static_cast<uint64_t>(*PTAPEBACKGROUND())), alpha);
        auto borderGradient = Hypro::hyprActiveBorder();
        for (auto& color : borderGradient.m_colors)
            color = withAlpha(color, alpha);
        borderGradient.updateColorsOk();
        Render::GL::gl()->renderRect(ctx, panelPx, background,
                                     {.damage = &damageRegion, .round = radius});
        Render::GL::gl()->renderBorder(ctx, panelPx, borderGradient,
                                       {.round = radius, .borderSize = 1, .a = 1.F});
        Render::GL::gl()->renderTexture(ctx, f.framebuffer->getTexture(), surfacePixels,
                                        {.damage = &damageRegion, .a = alpha});
        return panelPx.y + panelPx.h;
    } catch (const std::exception&) {
        resetFilterBox();
        return 0;
    }
}

bool CCombinedOverview::editFilter(uint32_t sym, const std::string& text, uint32_t mods) {
    if (!filterBox || !filterBox->textbox->focused())
        return false;
    filterBox->surface->keyboardKey({.xkbKeysym = sym, .utf8 = text, .modMask = mods});
    filterBox->surface->keyboardKey({.xkbKeysym = sym, .down = false, .modMask = mods});
    return true;
}

bool CCombinedOverview::filterPointer(const Vector2D& pos, std::optional<bool> button) {
    if (!filterBox)
        return false;
    auto& f = *filterBox;
    if (!filterGrab && !f.box.containsPoint(pos)) {
        if (f.hovered)
            f.surface->pointerLeave();
        f.hovered = false;
        return false;
    }
    const Vector2D local{
        std::clamp(pos.x - f.box.x - FILTER_PAD_X, 0.0, f.box.w - 2 * FILTER_PAD_X),
        std::clamp(pos.y - f.box.y - FILTER_PAD_Y, 0.0, f.box.h - 2 * FILTER_PAD_Y)};
    if (!f.hovered)
        f.surface->pointerEnter(local);
    f.hovered = true;
    f.surface->pointerMotion(local);
    if (button) {
        filterGrab = *button;
        f.surface->pointerButton(Hyprtoolkit::Input::MOUSE_BUTTON_LEFT, *button);
    }
    return true;
}
