#include "core/workspace_tape.hpp"
#include "core/drag_drop.hpp"
#include "core/window_grid.hpp"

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

    std::vector<SWorkspaceTapeItem> makeItems(int count) {
        std::vector<SWorkspaceTapeItem> items;
        for (int i = 0; i < count; ++i) {
            SWorkspaceTapeItem item;
            item.key   = std::to_string(i + 1);
            item.label = std::to_string(i + 1);
            items.push_back(item);
        }
        return items;
    }

    void testMonitorEdges() {
        expect(tapeEdge("up") == ETapeEdge::TOP && tapeEdge("down") == ETapeEdge::BOTTOM &&
                   tapeEdge(" RIGHT ") == ETapeEdge::RIGHT && tapeEdge("left") == ETapeEdge::LEFT &&
                   tapeEdge("invalid") == ETapeEdge::TOP,
               "tape edge parsing");
        auto items             = makeItems(30);
        items[10].sourceAspect = 0.5;
        const SWorkspaceTapeOptions options{.marginX = 20, .gap = 10, .height = 100};
        for (const auto edge :
             {ETapeEdge::TOP, ETapeEdge::BOTTOM, ETapeEdge::LEFT, ETapeEdge::RIGHT}) {
            auto        layout = layoutMonitorTape(items, {1200, 600}, edge, options, 0);
            const auto& grid   = layout.gridArea;
            const auto& first  = layout.tiles.front();
            if (edge == ETapeEdge::TOP)
                expect(near(first.y, 20) && near(grid.y, 130), "top grid inset");
            if (edge == ETapeEdge::BOTTOM)
                expect(near(first.y, 480) && near(grid.h, 470), "bottom grid inset");
            if (edge == ETapeEdge::LEFT)
                expect(near(first.x, 20) && near(grid.x, 130), "left grid inset");
            if (edge == ETapeEdge::RIGHT)
                expect(near(first.x, 1080) && near(grid.w, 1070), "right grid inset");
            double scroll = 0;
            ensureWorkspaceTapeSelectionVisible(10, items.size(), layout, scroll);
            layout           = layoutMonitorTape(items, {1200, 600}, edge, options, scroll);
            const auto& tile = layout.tiles[10];
            expect(near(tile.w / tile.h, 0.5), "portrait preview stays upright");
            expect(layout.vertical ? near(tile.middle().y, 300) : near(tile.middle().x, 600),
                   "selection centered along tape");
            expect(workspaceTapeIndexAt(layout, tile.middle()) == 10, "scrolled drop target");
            expect(workspaceTapeIndexAt(layout, layout.tiles.back().middle()) == -1,
                   "off-monitor tiles cannot be drop targets");
        }
    }

    void testMixedOutputs() {
        struct Output {
            double width, height, scale;
        };
        auto items               = makeItems(12);
        items[1].sourceAspect    = 9.0 / 16;
        items[2].sourceAspect    = 32.0 / 9;
        items.back().placeholder = true;
        for (auto output :
             {Output{1920, 1080, 1}, Output{2160, 3840, 1.5}, Output{5120, 1440, 1.25},
              Output{1080, 1920, 2}, Output{1280, 720, 1.5}}) {
            const SSize size{output.width / output.scale, output.height / output.scale};
            for (auto edge :
                 {ETapeEdge::TOP, ETapeEdge::BOTTOM, ETapeEdge::LEFT, ETapeEdge::RIGHT}) {
                auto       layout = layoutMonitorTape(items, size, edge, {.height = 180}, 0);
                const auto grid =
                    layoutWindowGrid({{700, 400}, {300, 800}, {640, 360}}, layout.gridArea);
                for (auto tile : grid.tiles) {
                    expect(tile.x >= layout.gridArea.x - 1e-6 &&
                               tile.y >= layout.gridArea.y - 1e-6 &&
                               tile.x + tile.w <= layout.gridArea.x + layout.gridArea.w + 1e-6 &&
                               tile.y + tile.h <= layout.gridArea.y + layout.gridArea.h + 1e-6,
                           "grid fits logical output");
                    expect(workspaceTapeIndexAt(layout, tile.middle()) == -1, "grid outside tape");
                }
                double       scroll = 0;
                CDragTracker drag;
                drag.begin(0, grid.tiles.front().middle());
                for (int i : {0, 1, 2, 11}) {
                    ensureWorkspaceTapeSelectionVisible(i, items.size(), layout, scroll);
                    layout = layoutMonitorTape(items, size, edge, {.height = 180}, scroll);
                    const auto& tile = layout.tiles[i];
                    expect(
                        near(tile.w / tile.h,
                             items[i].sourceAspect > 0 ? items[i].sourceAspect : size.w / size.h),
                        "source aspect preserved on mixed displays");
                    expect(tile.x >= -1e-6 && tile.y >= -1e-6 &&
                               (tile.x + tile.w) * output.scale <= output.width + 1e-6 &&
                               (tile.y + tile.h) * output.scale <= output.height + 1e-6,
                           "selected tile fits physical output");
                    auto point = tile.middle();
                    point.x    = std::round(point.x * output.scale) / output.scale;
                    point.y    = std::round(point.y * output.scale) / output.scale;
                    drag.update(point);
                    const auto target = drag.targetAt(point, layout, items);
                    expect(target.workspaceIndex == i &&
                               target.kind ==
                                   (i == 11 ? EDropTargetKind::CREATE_WORKSPACE :
                                              EDropTargetKind::WORKSPACE),
                           "drop on pixel-rounded tile center");
                }
            }
        }
    }

    void testLongTape() {
        const auto items  = makeItems(1000);
        double     scroll = 0;
        auto       layout = layoutWorkspaceTape(items, 800, 10, 1.5);
        expect(workspaceTapeIndexAt(layout, {810, 20}) == -1, "hit beyond right monitor edge");
        for (int index : {999, 500, 0}) {
            ensureWorkspaceTapeSelectionVisible(index, 1000, layout, scroll);
            layout           = layoutWorkspaceTape(items, 800, 10, 1.5, {}, scroll);
            const auto& tile = layout.tiles[index];
            if (index == 500)
                expect(near(tile.middle().x, 400), "middle workspace should be centered");
            expect(tile.x >= 0 && tile.x + tile.w <= 800, "selection not fully visible");
            expect(workspaceTapeIndexAt(layout, {tile.x + 1, 20}) == index, "wrong scrolled index");
            expect(workspaceTapeIndexAt(layout, {-20, 20}) == -1, "hit beyond left monitor edge");
        }
    }

    void testMixedMonitorTape() {
        auto items            = makeItems(3);
        items[0].sourceAspect = 0.5;
        items[1].sourceAspect = 2;
        items[2].sourceAspect = 3;
        const auto fit        = layoutWorkspaceTape(items, 1000, 0, 1);
        expect(near(fit.tiles[0].w, 48) && near(fit.tiles[2].w, 288), "source aspect ratios");
        expect(near(fit.tiles.front().x + fit.tiles.back().x + fit.tiles.back().w, 1000),
               "mixed-width tape centered");
        auto   layout = layoutWorkspaceTape(items, 300, 0, 1);
        double scroll = 0;
        ensureWorkspaceTapeSelectionVisible(1, 3, layout, scroll);
        layout = layoutWorkspaceTape(items, 300, 0, 1, {}, scroll);
        expect(near(layout.tiles[1].middle().x, 150), "mixed-width selection centered");
        for (double delta : {50., -50.}) {
            scroll += delta;
            layout = layoutWorkspaceTape(items, 300, 0, 1, {}, scroll);
            expect(near(layout.tiles[1].middle().x, delta > 0 ? 100 : 150),
                   "manual pan in both directions");
        }
    }

    void testTileWidthClamping() {
        const auto            ITEMS = makeItems(1);

        SWorkspaceTapeOptions options;
        options.height       = 100.0;
        options.minTileWidth = 120.0;
        options.maxTileWidth = 260.0;

        const auto NORMAL = layoutWorkspaceTape(ITEMS, 1000.0, 10.0, 16.0 / 9.0, options);
        expect(near(NORMAL.tileWidth, 100.0 * 16.0 / 9.0), "tile width is height * monitor aspect");
        expect(near(NORMAL.tileHeight, 100.0), "tile height matches option");

        const auto WIDE = layoutWorkspaceTape(ITEMS, 1000.0, 10.0, 4.0, options);
        expect(near(WIDE.tileWidth, 260.0), "tile width clamps to maxTileWidth");
        expect(near(WIDE.tileWidth / WIDE.tileHeight, 4.0), "max-clamped tile preserves aspect");

        const auto NARROW = layoutWorkspaceTape(ITEMS, 1000.0, 10.0, 0.5, options);
        expect(near(NARROW.tileWidth, 120.0), "tile width clamps to minTileWidth");
        expect(near(NARROW.tileWidth / NARROW.tileHeight, 0.5),
               "min-clamped tile preserves aspect");

        const auto INVALID_ASPECT = layoutWorkspaceTape(ITEMS, 1000.0, 10.0, 0.0, options);
        expect(near(INVALID_ASPECT.tileWidth, 120.0),
               "non-positive aspect falls back to minTileWidth");
    }

    void testLayoutGeometry() {
        const auto            ITEMS = makeItems(3);

        SWorkspaceTapeOptions options;
        options.marginX      = 24.0;
        options.gap          = 12.0;
        options.height       = 100.0;
        options.minTileWidth = 120.0;
        options.maxTileWidth = 260.0;

        const auto LAYOUT = layoutWorkspaceTape(ITEMS, 1000.0, 10.0, 1.5, options);

        expect(LAYOUT.tiles.size() == 3, "one tile per item");
        expect(near(LAYOUT.tileWidth, 150.0), "tile width 150");
        expect(near(LAYOUT.tileHeight, 100.0), "tile height 100");
        expect(near(LAYOUT.contentWidth, 24.0 * 2.0 + 3.0 * 150.0 + 2.0 * 12.0),
               "content width includes margins and gaps");
        expect(near(LAYOUT.maxScroll, 0.0), "wide viewport has no scroll");

        const double CENTERED_X0 = (1000.0 - 522.0) / 2.0 + 24.0;
        expect(near(LAYOUT.tiles[0].x, CENTERED_X0),
               "first tile is centered when the tape fits the viewport");
        expect(near(LAYOUT.tiles[0].y, 10.0), "tile top matches layout top");
        expect(near(LAYOUT.tiles[0].w, 150.0), "tile width stored");
        expect(near(LAYOUT.tiles[0].h, 100.0), "tile height stored");
        expect(near(LAYOUT.tiles[1].x, CENTERED_X0 + 150.0 + 12.0), "second tile x");
        expect(near(LAYOUT.tiles[2].x, CENTERED_X0 + 2.0 * (150.0 + 12.0)), "third tile x");

        const auto SCROLLED = layoutWorkspaceTape(ITEMS, 1000.0, 10.0, 1.5, options, 50.0);
        expect(near(SCROLLED.tiles[0].x, CENTERED_X0),
               "scroll clamps to zero and stays centered when unsupported");

        const auto NARROW = layoutWorkspaceTape(ITEMS, 300.0, 10.0, 1.5, options, 50.0);
        expect(near(NARROW.maxScroll, 522.0 - 300.0), "maxScroll = contentWidth - viewportWidth");
        expect(near(NARROW.tiles[0].x, 24.0 - 50.0), "scroll offset shifts tiles left");
        expect(near(NARROW.tiles[2].x, 24.0 + 2.0 * 162.0 - 50.0), "last tile shifted");

        const auto CLAMPED = layoutWorkspaceTape(ITEMS, 300.0, 10.0, 1.5, options, 9999.0);
        expect(near(CLAMPED.tiles[0].x, 24.0 - 222.0), "oversized scroll clamps to maxScroll");
        expect(near(CLAMPED.tiles[2].x + CLAMPED.tiles[2].w, 300.0 - 24.0),
               "max scroll leaves right margin visible");

        const auto NEGATIVE = layoutWorkspaceTape(ITEMS, 300.0, 10.0, 1.5, options, -50.0);
        expect(near(NEGATIVE.tiles[0].x, 24.0), "negative scroll clamps to zero");
    }

    void testPlaceholdersAndEmpty() {
        auto               items = makeItems(2);
        SWorkspaceTapeItem placeholder;
        placeholder.key         = "3";
        placeholder.label       = "+";
        placeholder.placeholder = true;
        items.push_back(placeholder);

        SWorkspaceTapeOptions options;
        options.marginX = 10.0;
        options.gap     = 5.0;
        options.height  = 50.0;

        const auto LAYOUT = layoutWorkspaceTape(items, 1000.0, 0.0, 2.0, options);
        expect(LAYOUT.tiles.size() == 3, "placeholder is laid out like an item");
        expect(near(LAYOUT.tiles[2].x, LAYOUT.tiles[0].x + 2.0 * (LAYOUT.tileWidth + 5.0)),
               "placeholder has regular spacing");
        expect(near(LAYOUT.tiles[2].w, LAYOUT.tileWidth), "placeholder has regular width");

        const std::vector<SWorkspaceTapeItem> EMPTY;
        const auto EMPTY_LAYOUT = layoutWorkspaceTape(EMPTY, 1000.0, 0.0, 2.0, options);
        expect(EMPTY_LAYOUT.tiles.empty(), "empty items produce no tiles");
        expect(near(EMPTY_LAYOUT.contentWidth, 0.0), "empty content width is zero");
        expect(near(EMPTY_LAYOUT.maxScroll, 0.0), "empty max scroll is zero");
        expect(near(EMPTY_LAYOUT.tileWidth, 100.0), "empty layout still derives tile width");
    }

    void testHitTesting() {
        const auto            ITEMS = makeItems(3);
        SWorkspaceTapeOptions options;
        options.marginX = 20.0;
        options.gap     = 10.0;
        options.height  = 60.0;

        const auto   LAYOUT = layoutWorkspaceTape(ITEMS, 1000.0, 30.0, 2.0, options);
        const auto   W      = LAYOUT.tileWidth;
        const auto   H      = LAYOUT.tileHeight;
        const double X0     = LAYOUT.tiles[0].x;

        expect(workspaceTapeIndexAt(LAYOUT, {X0 + W * 0.5, 30.0 + H * 0.5}) == 0,
               "hit first tile center");
        expect(workspaceTapeIndexAt(LAYOUT, {X0 + W + 10.0 + W * 0.5, 30.0 + H * 0.5}) == 1,
               "hit second tile center");
        expect(workspaceTapeIndexAt(LAYOUT, {X0 + 2.0 * (W + 10.0) + 1.0, 30.0 + 1.0}) == 2,
               "hit third tile interior");

        expect(workspaceTapeIndexAt(LAYOUT, {X0, 30.0}) == 0, "top-left tile edge is inclusive");
        expect(workspaceTapeIndexAt(LAYOUT, {X0 + W, 30.0 + H * 0.5}) == -1,
               "right edge is exclusive and gap misses");
        expect(workspaceTapeIndexAt(LAYOUT, {X0 + W * 0.5, 30.0 + H}) == -1,
               "bottom edge is exclusive");
        expect(workspaceTapeIndexAt(LAYOUT, {X0 - 0.1, 30.0}) == -1, "left of first tile misses");
        expect(workspaceTapeIndexAt(LAYOUT, {5000.0, 40.0}) == -1, "outside tape misses");

        const auto SCROLLED = layoutWorkspaceTape(ITEMS, 250.0, 30.0, 2.0, options, 150.0);
        expect(workspaceTapeIndexAt(SCROLLED, {20.0 + W + 10.0 - 150.0 + 10.0, 31.0}) == 1,
               "scrolled hit testing follows shifted coordinates");
        expect(workspaceTapeIndexAt(SCROLLED, {-5.0, 31.0}) == -1,
               "scrolled first tile is offscreen");
    }

    void testSelectionMovement() {
        expect(moveWorkspaceTapeSelection(0, 0, 1) == -1, "no items yields -1");
        expect(moveWorkspaceTapeSelection(0, 1, 1) == 0, "single item clamps");
        expect(moveWorkspaceTapeSelection(0, 1, -1) == 0, "single item clamps backwards");

        expect(moveWorkspaceTapeSelection(1, 3, 1) == 2, "move right");
        expect(moveWorkspaceTapeSelection(1, 3, -1) == 0, "move left");
        expect(moveWorkspaceTapeSelection(2, 3, 1) == 2, "no wrap clamps at end");
        expect(moveWorkspaceTapeSelection(0, 3, -1) == 0, "no wrap clamps at start");

        expect(moveWorkspaceTapeSelection(2, 3, 1, true) == 0, "wrap right to start");
        expect(moveWorkspaceTapeSelection(0, 3, -1, true) == 2, "wrap left to end");
        expect(moveWorkspaceTapeSelection(1, 3, 5, true) == 0, "wrap large positive delta");
        expect(moveWorkspaceTapeSelection(1, 3, -5, true) == 2, "wrap large negative delta");

        expect(moveWorkspaceTapeSelection(5, 3, 1) == 2, "large current clamps into range");
        expect(moveWorkspaceTapeSelection(-1, 3, 1) == 0, "negative current moves to first");
        expect(moveWorkspaceTapeSelection(-1, 3, -1) == 2, "negative current moves to last");
    }

    void testScrollClampingAndEnsureVisible() {
        const auto            ITEMS = makeItems(4);
        SWorkspaceTapeOptions options;
        options.marginX      = 20.0;
        options.gap          = 10.0;
        options.height       = 100.0;
        options.minTileWidth = 120.0;
        options.maxTileWidth = 260.0;

        const auto LAYOUT = layoutWorkspaceTape(ITEMS, 400.0, 0.0, 1.5, options);
        // tile width 150, content = 40 + 600 + 30 = 670, maxScroll = 270
        expect(near(LAYOUT.maxScroll, 270.0), "expected max scroll");

        expect(near(clampWorkspaceTapeScroll(-20.0, LAYOUT), 0.0), "clamp negative scroll");
        expect(near(clampWorkspaceTapeScroll(100.0, LAYOUT), 100.0), "keep valid scroll");
        expect(near(clampWorkspaceTapeScroll(999.0, LAYOUT), 270.0), "clamp oversized scroll");

        SWorkspaceTapeLayout NO_SCROLL;
        NO_SCROLL.maxScroll = 0.0;
        expect(near(clampWorkspaceTapeScroll(50.0, NO_SCROLL), 0.0),
               "zero maxScroll always clamps to zero");

        double scroll = 0.0;
        ensureWorkspaceTapeSelectionVisible(0, 4, LAYOUT, scroll);
        expect(near(scroll, 0.0), "visible first item does not scroll");

        double scroll2 = 0.0;
        ensureWorkspaceTapeSelectionVisible(3, 4, LAYOUT, scroll2);
        expect(near(scroll2, 270.0), "last item clamps to right margin");
        expect(scroll2 <= LAYOUT.maxScroll + 1e-9, "ensure clamps to maxScroll");
        const auto LAYOUT3 = layoutWorkspaceTape(ITEMS, 400.0, 0.0, 1.5, options, scroll2);
        expect(LAYOUT3.tiles[3].x >= -1e-9 &&
                   LAYOUT3.tiles[3].x + LAYOUT3.tiles[3].w <= 400.0 + 1e-9,
               "last item is fully visible after ensure");

        const auto SCROLLED_LAYOUT = layoutWorkspaceTape(ITEMS, 400.0, 0.0, 1.5, options, 250.0);
        double     scroll3         = 250.0;
        ensureWorkspaceTapeSelectionVisible(0, 4, SCROLLED_LAYOUT, scroll3);
        expect(near(scroll3, 0.0), "first item clamps to left margin");
        const auto LAYOUT0 = layoutWorkspaceTape(ITEMS, 400.0, 0.0, 1.5, options, scroll3);
        expect(LAYOUT0.tiles[0].x >= -1e-9, "first item left edge visible after ensure");

        double scroll4 = 270.0;
        ensureWorkspaceTapeSelectionVisible(2, 4, SCROLLED_LAYOUT, scroll4);
        expect(near(scroll4, 215.0), "already visible item moves to center");

        double scrollPartial = 250.0;
        ensureWorkspaceTapeSelectionVisible(1, 4, SCROLLED_LAYOUT, scrollPartial);
        expect(near(scrollPartial, 55.0), "partially clipped item moves to center");

        double scroll5 = 50.0;
        ensureWorkspaceTapeSelectionVisible(10, 4, LAYOUT, scroll5);
        expect(near(scroll5, 50.0), "invalid selection leaves clamped scroll");

        double     scroll6      = 500.0;
        const auto EMPTY_LAYOUT = layoutWorkspaceTape({}, 400.0, 0.0, 1.5, options);
        ensureWorkspaceTapeSelectionVisible(0, 0, EMPTY_LAYOUT, scroll6);
        expect(near(scroll6, 0.0), "empty layout clamps scroll");
    }
}

int main() {
    testMonitorEdges();
    testMixedOutputs();
    testTileWidthClamping();
    testLongTape();
    testMixedMonitorTape();
    testLayoutGeometry();
    testPlaceholdersAndEmpty();
    testHitTesting();
    testSelectionMovement();
    testScrollClampingAndEnsureVisible();

    if (g_failures != 0) {
        std::cerr << g_failures << " test(s) failed\n";
        return 1;
    }

    std::cout << "workspace_tape_test: all tests passed\n";
    return 0;
}
