#include "overview.hpp"
#include <hyprland/src/hyprtoolkit/Host.hpp>
#include <hyprland/src/render/Framebuffer.hpp>
#include <hyprland/src/render/OpenGL.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprtoolkit/core/EmbeddedBackend.hpp>
#include <hyprtoolkit/element/Textbox.hpp>
#include <hyprtoolkit/window/EmbeddedSurface.hpp>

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

double CCombinedOverview::drawFilterBox(Render::CRenderContext& ctx, double scale, float alpha) {
    const auto&  area  = tapeLayout.gridArea;
    const double width = std::min(420., std::floor(area.w * .72));
    if (width < 80 || area.h < FILTER_HEIGHT + 2 * FILTER_MARGIN || !Toolkit::host() ||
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
            using Size     = Hyprtoolkit::CDynamicSize;
            f->textbox =
                Hyprtoolkit::CTextboxBuilder::begin()
                    ->placeholder("Filter windows")
                    ->defaultText(std::string(filterQuery))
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
        const auto pixels = f.box.copy().scale(scale).round();
        const bool resize = f.framebuffer->m_size != pixels.size() || f.scale != scale;
        if (resize) {
            if (!f.framebuffer->alloc(pixels.w, pixels.h)) {
                resetFilterBox();
                return 0;
            }
            f.surface->resize(f.box.size(), pixels.size(), scale);
            f.scale = scale;
            f.dirty = true;
        }
        if (f.dirty) {
            f.dirty = false;
            Render::GL::CFramebufferBindingGuard guard(Render::renderer()->glBackend());
            f.framebuffer->bind();
            f.surface->render(resize ? 0 : 1);
        }
        CRegion damageRegion{0, 0, INT16_MAX, INT16_MAX};
        Render::GL::gl()->renderTexture(ctx, f.framebuffer->getTexture(), pixels,
                                        {.damage = &damageRegion, .a = alpha});
        return pixels.y + pixels.h;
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
    auto&      f     = *filterBox;
    const auto local = pos - f.box.pos();
    if (!filterGrab && !f.box.containsPoint(pos)) {
        if (f.hovered)
            f.surface->pointerLeave();
        f.hovered = false;
        return false;
    }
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
