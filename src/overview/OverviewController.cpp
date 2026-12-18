#include "OverviewController.hpp"
#include "ui/overview.hpp"
#include "render/render.hpp"
#include "session.hpp"

#include <hyprland/src/input/InputManager.hpp>
#include <hyprland/src/output/Monitor.hpp>
#include <hyprland/src/pointer/cursor/CursorShapeOverrideController.hpp>
#include <hyprland/src/state/MonitorState.hpp>

namespace Overview {
    CController& controller() {
        static CController instance;
        return instance;
    }

    SP<CCombinedOverview> CController::active() const {
        return m_active;
    }

    SP<CCombinedOverview> CController::forMonitor(const PHLMONITOR& monitor) const {
        if (monitor) {
            for (const auto& view : m_views) {
                if (view->pMonitor == monitor)
                    return view;
            }
        }
        return nullptr;
    }

    void CController::open(const PHLMONITOR&                    monitor,
                           const Hypro::SWindowOverviewOptions& options) {
        reset();
        const auto addView = [&](const PHLMONITOR& output) {
            auto view    = makeShared<CCombinedOverview>(output, options);
            view->m_self = view;
            m_views.push_back(view);
        };
        addView(monitor);
        if (m_views.front()->monitorScope.perMonitor()) {
            for (const auto& output : State::monitorState()->monitors()) {
                if (output && output != monitor && output->m_enabled && !output->isMirror())
                    addView(output);
            }
        }
        activate(m_views.front());
        installInputHooks();
    }

    void CController::activate(const SP<CCombinedOverview>& view) {
        if (view == m_active)
            return;
        if (m_active) {
            m_active->stopKeyRepeat();
            m_active->resetFilterBox();
            m_active->damage();
            if (m_active->cursorOverrideSet)
                Pointer::Cursor::overrideController()->unsetOverride(
                    Pointer::Cursor::CURSOR_OVERRIDE_UNKNOWN);
            m_active->cursorOverrideSet = false;
        }
        m_active = view;
        if (!view->isSuspended()) {
            Pointer::Cursor::overrideController()->setOverride(
                "left_ptr", Pointer::Cursor::CURSOR_OVERRIDE_UNKNOWN);
            view->cursorOverrideSet = true;
        }
        view->damage();
    }

    void CController::routePointer(const Vector2D& globalPos) {
        // Keep a grab on its source until release, even across output boundaries.
        if (!m_active || m_views.size() < 2 || m_active->closing || m_active->drag.active() ||
            m_active->filterGrab || m_active->touchActive || m_active->swipeActive)
            return;
        for (const auto& view : m_views) {
            const auto monitor = view->pMonitor.lock();
            if (monitor && monitor->logicalBox().containsPoint(globalPos)) {
                activate(view);
                return;
            }
        }
    }

    void CController::installInputHooks() {
        auto& input = Event::bus()->m_events.input;
        m_listeners.mouseMove =
            input.mouse.move.listen([this](Vector2D, Event::SCallbackInfo& info) {
                const auto pos = Input::mgr()->getMouseCoordsInternal();
                routePointer(pos);
                if (!m_active || m_active->isSuspended())
                    return;
                info.cancelled = true;
                m_active->pointerMove(pos);
            });
        const auto touchGlobal = [this](const Vector2D& normalized) -> Vector2D {
            const auto monitor = m_active->pMonitor.lock();
            if (!monitor)
                return {};
            return monitor->m_position + normalized * monitor->m_size;
        };
        m_listeners.touchMove = input.touch.motion.listen(
            [this, touchGlobal](const ITouch::SMotionEvent& event, Event::SCallbackInfo& info) {
                if (!m_active || m_active->isSuspended())
                    return;
                info.cancelled = true;
                m_active->touchMove(touchGlobal(event.pos), event.touchID);
            });
        m_listeners.touchDown = input.touch.down.listen(
            [this, touchGlobal](const ITouch::SDownEvent& event, Event::SCallbackInfo& info) {
                if (event.device && !event.device->m_boundOutput.empty()) {
                    for (const auto& view : m_views) {
                        if (view->pMonitor && view->pMonitor->m_name == event.device->m_boundOutput)
                            routePointer(view->pMonitor->logicalBox().middle());
                    }
                }
                if (!m_active || m_active->isSuspended())
                    return;
                info.cancelled = true;
                m_active->touchDown(touchGlobal(event.pos), event.touchID);
            });
        m_listeners.touchUp =
            input.touch.up.listen([this](const ITouch::SUpEvent&, Event::SCallbackInfo& info) {
                if (!m_active || m_active->isSuspended() || !m_active->touchActive)
                    return;
                info.cancelled = true;
                m_active->touchUp();
            });
        m_listeners.touchCancel = input.touch.cancel.listen(
            [this](const ITouch::SCancelEvent&, Event::SCallbackInfo& info) {
                if (!m_active || m_active->isSuspended() || !m_active->touchActive)
                    return;
                info.cancelled = true;
                m_active->touchCancel();
            });
    }

    void CController::beginClose() {
        for (const auto& view : m_views)
            view->beginClose();
    }

    void CController::damageAll() {
        for (const auto& view : m_views)
            view->damage();
    }

    void CController::reset() {
        m_listeners = {};
        for (const auto& view : m_views)
            view->damage();
        m_active.reset();
        m_views.clear();
    }
}

bool overviewActive() {
    return Overview::controller().active() && overviewSessionAllowed();
}

bool overviewActiveForMonitor(PHLMONITOR monitor) {
    return overviewActive() && Overview::controller().forMonitor(monitor);
}

void closeOverviewImmediately() {
    Overview::controller().reset();
    removeRenderPasses();
}
