#include "pass_element.hpp"
#include "overview.hpp"

#include <hyprland/src/output/Monitor.hpp>

std::vector<UP<IPassElement>> CHyproPassElement::draw(Render::CRenderContext& ctx) {
    if (const auto view = m_view.lock(); view && overviewActive()) {
        if (m_foreground)
            view->drawForeground(ctx);
        else
            view->drawBackground(ctx);
    }

    return {};
}

bool CHyproPassElement::needsLiveBlur(Render::CRenderContext&) {
    const auto view = m_view.lock();
    return !m_foreground && view && overviewActive() && view->backgroundBlurEnabled();
}

bool CHyproPassElement::needsPrecomputeBlur(Render::CRenderContext&) {
    return false;
}

std::optional<CBox> CHyproPassElement::boundingBox(Render::CRenderContext&) {
    const auto view = m_view.lock();
    if (!overviewActive() || !view || !view->pMonitor)
        return std::nullopt;

    return CBox{{0, 0}, view->pMonitor->m_size};
}

CRegion CHyproPassElement::opaqueRegion(Render::CRenderContext&) {
    const auto view = m_view.lock();
    if (m_foreground || !overviewActive() || !view || !view->pMonitor)
        return {};

    if (!view->occludesScene())
        return {};

    return CBox{{0, 0}, view->pMonitor->m_size};
}

bool CHyproPassElement::requiresFullDamage(Render::CRenderContext&) {
    // The overview tint, live blur and scale/fade transforms cover the whole monitor.
    // Client damage (for example a video frame) is partial, so repainting only that
    // region would composite the overlay over stale swapchain pixels and flicker.
    const auto view = m_view.lock();
    return overviewActive() && view && view->pMonitor;
}
