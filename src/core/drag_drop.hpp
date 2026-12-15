#pragma once

#include "workspace_tape.hpp"

#include <string>
#include <vector>

namespace Hypro {
    enum class EDropTargetKind {
        NONE,
        WORKSPACE,
        CREATE_WORKSPACE
    };

    struct SDropTarget {
        EDropTargetKind kind           = EDropTargetKind::NONE;
        int             workspaceIndex = -1;
        std::string     workspaceKey;
    };

    class CDragTracker {
      public:
        void        begin(int windowIndex, SPoint origin, double threshold = 6.0);
        bool        update(SPoint pointer);
        void        cancel();
        bool        active() const;
        bool        dragging() const;
        int         windowIndex() const;
        SPoint      origin() const;
        SDropTarget targetAt(SPoint pointer, const SWorkspaceTapeLayout& tapeLayout,
                             const std::vector<SWorkspaceTapeItem>& items) const;

      private:
        bool   m_active      = false;
        bool   m_dragging    = false;
        int    m_windowIndex = -1;
        SPoint m_origin;
        double m_threshold = 6.0;
    };
}
