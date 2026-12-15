#include "core/drag_drop.hpp"

#include <cmath>
#include <iostream>
#include <string>
#include <vector>

using namespace Hypro;

namespace {
    int  g_failures = 0;

    void expect(bool condition, const std::string& message) {
        if (!condition) {
            ++g_failures;
            std::cerr << "FAIL: " << message << "\n";
        }
    }

    bool near(double a, double b, double eps = 1e-6) {
        return std::fabs(a - b) <= eps;
    }

    std::vector<SWorkspaceTapeItem> makeItems() {
        std::vector<SWorkspaceTapeItem> items;

        SWorkspaceTapeItem              first;
        first.key   = "1";
        first.label = "1";
        items.push_back(first);

        SWorkspaceTapeItem second;
        second.key    = "3";
        second.label  = "3";
        second.active = true;
        items.push_back(second);

        SWorkspaceTapeItem special;
        special.key     = "special:scratch";
        special.label   = "scratch";
        special.special = true;
        items.push_back(special);

        SWorkspaceTapeItem placeholder;
        placeholder.key         = "4";
        placeholder.label       = "+";
        placeholder.placeholder = true;
        items.push_back(placeholder);

        return items;
    }

    SWorkspaceTapeLayout makeLayout(const std::vector<SWorkspaceTapeItem>& items,
                                    double viewportWidth = 2000.0, double scroll = 0.0) {
        SWorkspaceTapeOptions options;
        options.marginX      = 20.0;
        options.gap          = 10.0;
        options.height       = 100.0;
        options.minTileWidth = 120.0;
        options.maxTileWidth = 260.0;
        return layoutWorkspaceTape(items, viewportWidth, 10.0, 1.5, options, scroll);
    }

    void testLifecycleAndThreshold() {
        CDragTracker tracker;
        expect(!tracker.active(), "new tracker inactive");
        expect(!tracker.dragging(), "new tracker not dragging");
        expect(tracker.windowIndex() == -1, "new tracker has no window index");
        expect(near(tracker.origin().x, 0.0) && near(tracker.origin().y, 0.0),
               "new tracker origin is zero");
        expect(!tracker.update({50.0, 50.0}), "inactive update returns false");

        tracker.begin(4, {10.0, 20.0}, 6.0);
        expect(tracker.active(), "begin activates tracker");
        expect(!tracker.dragging(), "begin does not start dragging");
        expect(tracker.windowIndex() == 4, "window index stored");
        expect(near(tracker.origin().x, 10.0) && near(tracker.origin().y, 20.0), "origin stored");

        expect(!tracker.update({15.0, 20.0}), "below threshold returns false");
        expect(!tracker.dragging(), "below threshold not dragging");
        expect(tracker.active(), "still active below threshold");

        expect(tracker.update({16.0, 20.0}), "exact threshold returns true");
        expect(tracker.dragging(), "threshold crossing starts dragging");

        expect(tracker.update({200.0, 200.0}), "update stays true while dragging");
        expect(tracker.dragging(), "dragging persists");
    }

    void testDiagonalThresholdAndCancel() {
        CDragTracker tracker;
        tracker.begin(1, {0.0, 0.0}, 5.0);
        expect(!tracker.update({3.0, 3.0}), "diagonal distance 4.24 below threshold 5");
        expect(tracker.update({4.0, 3.0}), "diagonal distance 5 reaches threshold");

        tracker.cancel();
        expect(!tracker.active(), "cancel deactivates tracker");
        expect(!tracker.dragging(), "cancel clears dragging");
        expect(tracker.windowIndex() == -1, "cancel clears window index");
        expect(near(tracker.origin().x, 0.0) && near(tracker.origin().y, 0.0),
               "cancel clears origin");
        expect(!tracker.update({100.0, 100.0}), "update after cancel returns false");
        expect(!tracker.active(), "update after cancel keeps tracker inactive");

        tracker.begin(7, {5.0, 5.0});
        expect(!tracker.update({10.0, 5.0}), "default threshold 6 not reached at 5");
        expect(!tracker.dragging(), "default threshold not crossed at 5");
        expect(tracker.update({11.0, 5.0}), "default threshold 6 reached at 6");

        tracker.begin(8, {50.0, 50.0});
        expect(tracker.active() && !tracker.dragging(), "begin resets dragging state");
        expect(tracker.windowIndex() == 8, "begin replaces window index");
        expect(tracker.update({50.0, 50.0}) == false, "new threshold not met at origin");

        tracker.begin(9, {50.0, 50.0}, 0.0);
        expect(tracker.update({50.0, 50.0}), "zero threshold triggers on update");
    }

    void testDropTargets() {
        const auto   ITEMS  = makeItems();
        const auto   LAYOUT = makeLayout(ITEMS);

        CDragTracker tracker;
        tracker.begin(0, {0.0, 0.0});
        tracker.update({20.0, 20.0});

        const auto& T0 = LAYOUT.tiles[0];
        const auto& T1 = LAYOUT.tiles[1];
        const auto& T2 = LAYOUT.tiles[2];
        const auto& T3 = LAYOUT.tiles[3];

        const auto  NORMAL = tracker.targetAt(T0.middle(), LAYOUT, ITEMS);
        expect(NORMAL.kind == EDropTargetKind::WORKSPACE, "normal tile is WORKSPACE");
        expect(NORMAL.workspaceIndex == 0, "normal tile index");
        expect(NORMAL.workspaceKey == "1", "normal tile key");

        const auto ACTIVE = tracker.targetAt(T1.middle(), LAYOUT, ITEMS);
        expect(ACTIVE.kind == EDropTargetKind::WORKSPACE, "active normal tile is WORKSPACE");
        expect(ACTIVE.workspaceIndex == 1, "second tile index");
        expect(ACTIVE.workspaceKey == "3", "second tile key");

        const auto SPECIAL = tracker.targetAt(T2.middle(), LAYOUT, ITEMS);
        expect(SPECIAL.kind == EDropTargetKind::WORKSPACE, "special tile is WORKSPACE");
        expect(SPECIAL.workspaceIndex == 2, "special tile index");
        expect(SPECIAL.workspaceKey == "special:scratch", "special tile key");

        const auto CREATE = tracker.targetAt(T3.middle(), LAYOUT, ITEMS);
        expect(CREATE.kind == EDropTargetKind::CREATE_WORKSPACE, "placeholder is CREATE_WORKSPACE");
        expect(CREATE.workspaceIndex == 3, "placeholder index");
        expect(CREATE.workspaceKey == "4", "placeholder key");

        const auto OUTSIDE_LEFT = tracker.targetAt({-5.0, T0.middle().y}, LAYOUT, ITEMS);
        expect(OUTSIDE_LEFT.kind == EDropTargetKind::NONE, "left of tape is NONE");
        expect(OUTSIDE_LEFT.workspaceIndex == -1, "NONE target index is -1");
        expect(OUTSIDE_LEFT.workspaceKey.empty(), "NONE target key is empty");

        const auto OUTSIDE_GAP =
            tracker.targetAt({T0.x + T0.w + 2.0, T0.middle().y}, LAYOUT, ITEMS);
        expect(OUTSIDE_GAP.kind == EDropTargetKind::NONE, "gap between tiles is NONE");

        const auto OUTSIDE_RIGHT =
            tracker.targetAt({T3.x + T3.w + 50.0, T3.middle().y}, LAYOUT, ITEMS);
        expect(OUTSIDE_RIGHT.kind == EDropTargetKind::NONE, "right of last tile is NONE");

        const auto OUTSIDE_VERTICAL = tracker.targetAt({T0.middle().x, T0.y - 1.0}, LAYOUT, ITEMS);
        expect(OUTSIDE_VERTICAL.kind == EDropTargetKind::NONE, "above tape is NONE");
    }

    void testScrolledAndMismatchedTargets() {
        const auto   ITEMS  = makeItems();
        const auto   LAYOUT = makeLayout(ITEMS, 400.0, 250.0);

        CDragTracker tracker;
        tracker.begin(2, {0.0, 0.0});
        tracker.update({10.0, 0.0});

        // Find a visible tile on the right and verify its index resolves.
        const auto& LAST = LAYOUT.tiles.back();
        expect(LAST.x >= 0.0 && LAST.x < 400.0, "last tile visible when scrolled");
        const auto TARGET = tracker.targetAt(LAST.middle(), LAYOUT, ITEMS);
        expect(TARGET.kind == EDropTargetKind::CREATE_WORKSPACE,
               "scrolled placeholder resolves to CREATE_WORKSPACE");
        expect(TARGET.workspaceIndex == 3, "scrolled placeholder index");
        expect(TARGET.workspaceKey == "4", "scrolled placeholder key");

        const auto OFFSCREEN =
            tracker.targetAt({LAYOUT.tiles[0].x + 1.0, LAYOUT.tiles[0].y - 5.0}, LAYOUT, ITEMS);
        expect(OFFSCREEN.kind == EDropTargetKind::NONE,
               "non-tile point in scrolled layout is NONE");

        std::vector<SWorkspaceTapeItem> fewer(ITEMS.begin(), ITEMS.begin() + 2);
        const auto                      MISSING = tracker.targetAt(LAST.middle(), LAYOUT, fewer);
        expect(MISSING.kind == EDropTargetKind::NONE, "tile beyond items list resolves to NONE");
    }
}

int main() {
    testLifecycleAndThreshold();
    testDiagonalThresholdAndCancel();
    testDropTargets();
    testScrolledAndMismatchedTargets();

    if (g_failures != 0) {
        std::cerr << g_failures << " test(s) failed\n";
        return 1;
    }

    std::cout << "drag_drop_test: all tests passed\n";
    return 0;
}
