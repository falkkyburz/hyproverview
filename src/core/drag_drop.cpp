#include "drag_drop.hpp"

#include <cmath>

namespace Hypro {
    void CDragTracker::begin(int windowIndex, SPoint origin, double threshold) {
        m_active      = true;
        m_dragging    = false;
        m_windowIndex = windowIndex;
        m_origin      = origin;
        m_threshold   = std::isfinite(threshold) && threshold > 0.0 ? threshold : 0.0;
    }

    bool CDragTracker::update(SPoint pointer) {
        if (!m_active)
            return false;

        if (!m_dragging) {
            const double DX   = pointer.x - m_origin.x;
            const double DY   = pointer.y - m_origin.y;
            const double DIST = std::hypot(DX, DY);
            if (DIST >= m_threshold)
                m_dragging = true;
        }

        return m_dragging;
    }

    void CDragTracker::cancel() {
        m_active      = false;
        m_dragging    = false;
        m_windowIndex = -1;
        m_origin      = {};
        m_threshold   = 6.0;
    }

    bool CDragTracker::active() const {
        return m_active;
    }

    bool CDragTracker::dragging() const {
        return m_active && m_dragging;
    }

    int CDragTracker::windowIndex() const {
        return m_windowIndex;
    }

    SPoint CDragTracker::origin() const {
        return m_origin;
    }

    SDropTarget CDragTracker::targetAt(SPoint pointer, const SWorkspaceTapeLayout& tapeLayout,
                                       const std::vector<SWorkspaceTapeItem>& items) const {
        SDropTarget target;

        const int   INDEX = workspaceTapeIndexAt(tapeLayout, pointer);
        if (INDEX < 0 || INDEX >= static_cast<int>(items.size()))
            return target;

        const auto& ITEM = items[static_cast<size_t>(INDEX)];
        target.kind =
            ITEM.placeholder ? EDropTargetKind::CREATE_WORKSPACE : EDropTargetKind::WORKSPACE;
        target.workspaceIndex = INDEX;
        target.workspaceKey   = ITEM.key;
        return target;
    }
}
