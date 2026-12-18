#pragma once
#include "core/privacy.hpp"

#define WLR_USE_UNSTABLE

#include <hyprland/src/desktop/DesktopTypes.hpp>
#include <hyprland/src/event/EventBus.hpp>
#include <xkbcommon/xkbcommon.h>

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/command.hpp"
#include "core/drag_drop.hpp"
#include "core/window_grid.hpp"
#include "core/keys.hpp"
#include "core/workspace_tape.hpp"
#include "render/labels.hpp"
#include "overview/OverviewController.hpp"

namespace EventLoop {
    class CEventLoopTimer;
}

namespace Render {
    class CRenderContext;
}

class CCombinedOverview {
  public:
    explicit CCombinedOverview(const PHLMONITOR&             monitor,
                               Hypro::SWindowOverviewOptions options = {});
    ~CCombinedOverview();

    void          render(Render::CRenderContext& ctx);
    void          drawBackground(Render::CRenderContext& ctx);
    void          drawForeground(Render::CRenderContext& ctx);
    void          damage();
    void          close(bool focusSelection = false, bool bringSelection = false,
                        bool replaceInitialSelection = false);
    void          activateSelection(bool bring = false, bool replaceInitial = false);
    void          moveSelection(int dx, int dy);
    void          moveWorkspaceSelection(int delta, bool switchWorkspace = true);
    void          selectWorkspace(int index, bool switchWorkspace);
    void          moveWorkspaceToOverviewMonitor(const PHLWORKSPACE& workspace);
    void          selectAt(const Vector2D& globalPos);
    void          pointerPress(const Vector2D& globalPos, uint32_t button);
    void          pointerRelease(const Vector2D& globalPos, uint32_t button);
    void          pointerMove(const Vector2D& globalPos);
    void          touchDown(const Vector2D& globalPos, int32_t touchID = 0);
    void          touchMove(const Vector2D& globalPos, int32_t touchID = 0);
    void          touchUp();
    void          touchCancel();
    bool          swipeBegin(uint32_t fingers);
    bool          swipeUpdate(uint32_t fingers, Vector2D delta);
    bool          swipeEnd(bool cancelled = false);
    bool          handleAxis(double delta);
    void          toggleFilterMode();
    bool          isAnimating() const;
    bool          backgroundBlurEnabled() const;
    bool          occludesScene() const;
    bool          isClosing() const;
    bool          isSuspended() const;

    PHLMONITORREF pMonitor;

  private:
    struct SWindowEntry {
        PHLWINDOW   window;
        std::string searchableText;
    };

    struct SWorkspaceEntry {
        PHLWORKSPACE              workspace;
        Hypro::SWorkspaceTapeItem item;
        std::vector<PHLWINDOW>    windows;
    };

    struct SFrameTile {
        PHLWINDOW window;
        CBox      tilePx;
        float     alpha    = 1.0F;
        bool      selected = false;
    };

    struct STapeFrame {
        size_t index = 0;
        CBox   boxPx;
        bool   selected    = false;
        bool   dropTarget  = false;
        bool   placeholder = false;
    };

    enum class EActiveSelection : uint8_t {
        WINDOW,
        WORKSPACE,
    };

    void collectWindows();
    bool inGridScope(const PHLWINDOW& window) const;
    void collectWorkspaces();
    void rebuildVisiblePreviews();
    void updateTapeLayout();
    void updateGridLayout();
    int  hoveredWindowIndex() const;
    int  hoveredWorkspaceIndex() const;
    void focusWindow(const PHLWINDOW& window, bool bring, bool replaceInitial);
    void runDefaultSelected();
    bool handleKeyPress(const IKeyboard::SKeyEvent& event);
    bool deleteFilterCharacter();
    void runRepeatableAction(Hypro::EKeyAction action, bool repeated);
    void startKeyRepeat(const SP<IKeyboard>& keyboard, uint32_t keycode, Hypro::EKeyAction action);
    void stopKeyRepeat();
    void setFilterQuery(std::string query);
    struct SFilterBox;
    static constexpr double FILTER_HEIGHT = 32;
    static constexpr double FILTER_MARGIN = 8;
    SP<SFilterBox>          filterBox;
    bool                    filterGrab = false;
    void                    resetFilterBox();
    uint32_t                deleteKeysym = XKB_KEY_BackSpace;
    double                  drawFilterBox(Render::CRenderContext& ctx, double scale, float alpha);
    bool                    filterPointer(const Vector2D& pos, std::optional<bool> button = {});
    bool                    editFilter(uint32_t sym, const std::string& text, uint32_t mods);
    void                    beginClose();
    void                    installChangeHooks();
    double                                animationVisibleAmount() const;
    bool                                  animationComplete() const;
    void                                  applyDropTarget(const Hypro::SDropTarget& target);
    void                                  switchToWorkspaceNumber(int number);
    PHLWORKSPACE                          createWorkspaceAfterLastNumbered();
    bool                                  hasOverlaySurface() const;
    bool                                  hasOpaqueOverlaySurface() const;
    void                                  refreshOverlaySuspension();

    Hypro::CMruOrder                      mruOrder;
    std::string                           windowOrder;
    Hypro::CMonitorScope                  monitorScope;
    bool                                  navigationWrap     = false;
    std::string                           animationStyle;
    std::vector<SWindowEntry>             allWindows;
    std::vector<SWindowEntry>             previews;
    std::vector<SWorkspaceEntry>          workspaces;
    std::vector<SFrameTile>               frameTiles;
    std::vector<STapeFrame>               tapeFrames;
    std::optional<Hypro::SKeyBindings>    keyBindings;
    uint64_t                              keyBindingsGeneration = 0;
    Hypro::SWorkspaceTapeLayout           tapeLayout;
    Hypro::SWindowGridLayout              gridLayout;
    std::vector<Hypro::SSize>             gridSizes;
    std::size_t                           matchedWindowCount = 0;
    Hypro::CDragTracker                   drag;
    Hypro::COverviewLabels                labels;
    Hypro::SWindowOverviewOptions         options;
    PHLWINDOW                             initialFocusedWindow;
    PHLWORKSPACE                          initialFocusedWorkspace;
    PHLWINDOW                             dragWindow;
    PHLWORKSPACE                          pendingWorkspaceSelection;
    Vector2D                              lastMousePosLocal;
    Vector2D                              pointerPosLocal;
    std::string                           filterQuery;
    int                                   selectedIndex           = -1;
    int                                   selectedWorkspaceIndex  = -1;
    int                                   dropWorkspace           = -1;
    EActiveSelection                      activeSelection         = EActiveSelection::WINDOW;
    double                                tapeScroll              = 0.0;
    bool                                  closing                 = false;
    bool                                  filterMode              = false;
    bool                                  cursorOverrideSet       = false;
    bool                                  overlaySuspended        = false;
    bool                                  overlayOpaque           = false;
    bool                                  windowsDirty            = true;
    bool                                  workspacesDirty         = true;
    bool                                  draggingWorkspaceSwitch = false;
    uint32_t                              pressedButton           = 0;
    bool                                  touchActive             = false;
    bool                                  touchOnTape             = false;
    bool                                  touchStartedOnGrid      = false;
    bool                                  touchScrollingTape      = false;
    int32_t                               activeTouchID           = -1;
    double                                touchStartScroll        = 0.0;
    Vector2D                              touchStartLocal;
    bool                                  swipeActive  = false;
    uint32_t                              swipeFingers = 0;
    Vector2D                              swipeAccum;
    std::chrono::steady_clock::time_point animationStartedAt;
    SP<EventLoop::CEventLoopTimer>        keyRepeatTimer;
    std::optional<uint32_t>               repeatingKey;
    WP<IKeyboard>                         repeatingKeyboard;
    Hypro::EKeyAction                     repeatingAction = Hypro::EKeyAction::PASS;
    Input::ModifierMask                   repeatingMods{Input::HL_MODIFIER_NONE};
    WP<CCombinedOverview>                 m_self;
    friend class Overview::CController;
    std::vector<CHyprSignalListener>      windowChangeHooks;

    friend void handleOverviewKey(const IKeyboard::SKeyEvent& event, Event::SCallbackInfo& info);
    friend void handleOverviewButton(const IPointer::SButtonEvent& event,
                                     Event::SCallbackInfo&         info);
    friend bool handleOverviewAxis(const IPointer::SAxisEvent& event, Event::SCallbackInfo& info);
};

bool                                      overviewActive();
void                                      closeOverviewImmediately();
void handleOverviewKey(const IKeyboard::SKeyEvent& event, Event::SCallbackInfo& info);
void handleOverviewButton(const IPointer::SButtonEvent& event, Event::SCallbackInfo& info);
bool handleOverviewAxis(const IPointer::SAxisEvent& event, Event::SCallbackInfo& info);
void resetOverviewInput();
void clearConsumedInput();
