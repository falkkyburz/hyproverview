#include "core/workspace_tape.hpp"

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
        // tile 3 base x = 20 + 3*160 = 500, right = 650, viewport = 400
        expect(near(scroll2, 250.0), "scrolls minimally so last item right edge is visible");
        expect(scroll2 <= LAYOUT.maxScroll + 1e-9, "ensure clamps to maxScroll");
        const auto LAYOUT3 = layoutWorkspaceTape(ITEMS, 400.0, 0.0, 1.5, options, scroll2);
        expect(LAYOUT3.tiles[3].x >= -1e-9 &&
                   LAYOUT3.tiles[3].x + LAYOUT3.tiles[3].w <= 400.0 + 1e-9,
               "last item is fully visible after ensure");

        const auto SCROLLED_LAYOUT = layoutWorkspaceTape(ITEMS, 400.0, 0.0, 1.5, options, 250.0);
        double     scroll3         = 250.0;
        ensureWorkspaceTapeSelectionVisible(0, 4, SCROLLED_LAYOUT, scroll3);
        // tile 0 x = 20 - 250 = -230; new scroll = 250 + (-230) = 20
        expect(near(scroll3, 20.0), "scrolls minimally left to reveal first item");
        const auto LAYOUT0 = layoutWorkspaceTape(ITEMS, 400.0, 0.0, 1.5, options, scroll3);
        expect(LAYOUT0.tiles[0].x >= -1e-9, "first item left edge visible after ensure");

        double scroll4 = 270.0;
        ensureWorkspaceTapeSelectionVisible(2, 4, SCROLLED_LAYOUT, scroll4);
        // tile 2 at scroll 250: x = 20+320-250 = 90, right=240, fully visible -> unchanged
        expect(near(scroll4, 270.0), "already visible item leaves clamped scroll unchanged");

        double scrollPartial = 250.0;
        ensureWorkspaceTapeSelectionVisible(1, 4, SCROLLED_LAYOUT, scrollPartial);
        // tile 1 at scroll 250: x = -70, partially clipped -> minimal scroll left to x = 0
        expect(near(scrollPartial, 180.0), "partially clipped item scrolls minimally into view");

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
    testTileWidthClamping();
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
