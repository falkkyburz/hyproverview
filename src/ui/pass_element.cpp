#include "pass_element.hpp"
#include "overview.hpp"

#include <hyprland/src/output/Monitor.hpp>

std::vector<UP<IPassElement>> CHyproPassElement::draw(Render::CRenderContext& ctx) {
    if (overviewActive()) {
        if (m_foreground)
            g_pOverview->drawForeground(ctx);
        else
            g_pOverview->drawBackground(ctx);
    }

    return {};
}

bool CHyproPassElement::needsLiveBlur(Render::CRenderContext&) {
    return !m_foreground && overviewActive() && g_pOverview->backgroundBlurEnabled();
}

bool CHyproPassElement::needsPrecomputeBlur(Render::CRenderContext&) {
    return false;
}

std::optional<CBox> CHyproPassElement::boundingBox(Render::CRenderContext&) {
    if (!overviewActive() || !g_pOverview->pMonitor)
        return std::nullopt;

    return CBox{{0, 0}, g_pOverview->pMonitor->m_size};
}

CRegion CHyproPassElement::opaqueRegion(Render::CRenderContext&) {
    if (m_foreground || !overviewActive() || !g_pOverview->pMonitor)
        return {};

    if (!g_pOverview->occludesScene())
        return {};

    return CBox{{0, 0}, g_pOverview->pMonitor->m_size};
}
