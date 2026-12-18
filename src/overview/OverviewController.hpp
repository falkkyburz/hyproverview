#pragma once

#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/helpers/math/Math.hpp>
#include <hyprland/src/helpers/signal/Signal.hpp>
#include <vector>

class CCombinedOverview;
namespace Hypro {
    struct SWindowOverviewOptions;
}

namespace Overview {
    // One session owns all output views. Only the active view handles seat input.
    class CController {
      public:
        void open(const PHLMONITOR& monitor, const Hypro::SWindowOverviewOptions& options);
        void routePointer(const Vector2D& globalPos);
        void beginClose();
        void damageAll();
        void reset();

        SP<CCombinedOverview> active() const;
        SP<CCombinedOverview> forMonitor(const PHLMONITOR& monitor) const;

      private:
        void                               installInputHooks();
        void                               activate(const SP<CCombinedOverview>& view);

        std::vector<SP<CCombinedOverview>> m_views;
        SP<CCombinedOverview>              m_active;
        struct {
            CHyprSignalListener mouseMove;
            CHyprSignalListener touchMove;
            CHyprSignalListener touchDown;
            CHyprSignalListener touchUp;
            CHyprSignalListener touchCancel;
        } m_listeners;
    };

    CController& controller();
}
