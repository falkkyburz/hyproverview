#include "core/window_grid.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

using namespace Hypro;

namespace {
    constexpr double EPS = 1e-9;

    void             expect(bool condition, const char* message) {
        if (!condition) {
            std::cerr << message << '\n';
            std::exit(1);
        }
    }

    bool near(double a, double b) {
        return std::abs(a - b) <= EPS;
    }

    bool boxNear(const SBox& a, const SBox& b) {
        return near(a.x, b.x) && near(a.y, b.y) && near(a.w, b.w) && near(a.h, b.h);
    }

    void testEmptyLayout() {
        const auto LAYOUT = layoutWindowGrid({}, {0.0, 0.0, 1600.0, 900.0});
        expect(LAYOUT.cols == 1, "empty layout cols changed");
        expect(LAYOUT.rows == 1, "empty layout rows changed");
        expect(LAYOUT.tiles.empty(), "empty layout produced tiles");
        expect(windowGridIndexAt(LAYOUT, {100.0, 100.0}) == -1,
               "empty layout hit test returned an index");
    }

    void testLayoutDimensions() {
        const SBox AREA{0.0, 0.0, 1600.0, 900.0};

        auto       single = layoutWindowGrid({{800.0, 600.0}}, AREA);
        expect(single.cols == 1 && single.rows == 1, "single window grid was not 1x1");
        expect(single.tiles.size() == 1, "single window tile count changed");

        auto two = layoutWindowGrid({{800.0, 600.0}, {640.0, 480.0}}, AREA);
        expect(two.cols == 2 && two.rows == 1, "two landscape windows did not use one row");

        auto four = layoutWindowGrid(
            {{800.0, 600.0}, {800.0, 600.0}, {800.0, 600.0}, {800.0, 600.0}}, AREA);
        expect(four.cols == 2 && four.rows == 2, "four landscape windows did not use a 2x2 grid");

        auto six = layoutWindowGrid({{800.0, 600.0},
                                     {800.0, 600.0},
                                     {800.0, 600.0},
                                     {800.0, 600.0},
                                     {800.0, 600.0},
                                     {800.0, 600.0}},
                                    {0.0, 0.0, 900.0, 600.0});
        expect(six.cols == 3 && six.rows == 2, "six windows in 3:2 area did not use a 3x2 grid");

        auto tall = layoutWindowGrid({{400.0, 800.0}, {400.0, 800.0}, {400.0, 800.0}},
                                     {0.0, 0.0, 400.0, 1200.0});
        expect(tall.cols == 1 && tall.rows == 3, "tall area did not prefer a single column");
    }

    void testMruOrder() {
        CMruOrder snapshot;
        for (auto id : {12, 7, 9, 0})
            snapshot.remember(id);
        expect(snapshot.order({0, 7, 12, 9}) == std::vector<std::size_t>{2, 1, 3, 0},
               "MRU ignored native history");
        expect(snapshot.previous({0, 7, 12, 9}, 12) == 1, "did not preselect previous window");
        expect(snapshot.previous({0, 9}, 12) == 1, "excluded windows changed previous selection");
        expect(snapshot.previous({12}, 12) == 0 && snapshot.previous({}, 12) == -1,
               "single or empty MRU selection invalid");
        expect(snapshot.order({32, 9, 12, 31}) == std::vector<std::size_t>{2, 1, 0, 3},
               "new windows did not follow surviving windows");
        expect(snapshot.order({31, 32, 9}) == std::vector<std::size_t>{2, 1, 0},
               "compositor restacking changed the frozen order");
    }

    void testDenseLayouts() {
        const auto ten =
            layoutWindowGrid(std::vector<SSize>(10, {1920, 1080}), {0, 156, 1920, 924}, {48, 24});
        expect(ten.cols == 4 && ten.rows == 3 && ten.tiles.front().w > 430,
               "widescreen previews wasted space in two rows");
        for (const auto area : {SBox{0, 160, 768, 1200}, SBox{0, 160, 2560, 560}}) {
            const auto grid =
                layoutWindowGrid(std::vector<SSize>(501, {1600, 900}), area, {48, 24});
            expect(grid.tiles.size() == 501, "dense grid lost windows");
            for (int i = 0; i < 501; ++i) {
                const auto& box = grid.tiles[i];
                expect(box.x >= 0 && box.y >= area.y && box.x + box.w <= area.w &&
                           box.y + box.h <= area.y + area.h,
                       "dense tile outside monitor");
                expect(windowGridIndexAt(grid, {box.x + box.w / 2, box.y + box.h / 2}) == i,
                       "dense tile unreachable");
            }
        }
    }

    void testLayoutInvariantsAndAspect() {
        const SBox               AREA{120.0, 80.0, 1600.0, 900.0};
        const SWindowGridOptions OPTIONS{20.0, 12.0};
        const std::vector<SSize> SIZES{
            {1920.0, 1080.0}, {500.0, 1000.0}, {800.0, 600.0}, {300.0, 900.0},
            {1024.0, 768.0},  {640.0, 360.0},  {400.0, 400.0},
        };

        const auto LAYOUT = layoutWindowGrid(SIZES, AREA, OPTIONS);
        expect(static_cast<int>(LAYOUT.tiles.size()) == static_cast<int>(SIZES.size()),
               "tile count differed from window count");

        const double INNER_X = AREA.x + OPTIONS.margin;
        const double INNER_Y = AREA.y + OPTIONS.margin;
        const double INNER_W = AREA.w - OPTIONS.margin * 2.0;
        const double INNER_H = AREA.h - OPTIONS.margin * 2.0;
        const double CELL_W  = (INNER_W - OPTIONS.gap * (LAYOUT.cols - 1)) / LAYOUT.cols;
        const double CELL_H  = (INNER_H - OPTIONS.gap * (LAYOUT.rows - 1)) / LAYOUT.rows;

        for (std::size_t i = 0; i < SIZES.size(); ++i) {
            const auto& TILE = LAYOUT.tiles[i];
            expect(TILE.w >= 1.0 && TILE.h >= 1.0, "tile had non-positive size");
            expect(TILE.x >= INNER_X - EPS && TILE.y >= INNER_Y - EPS,
                   "tile escaped the inset area origin");
            expect(TILE.x + TILE.w <= INNER_X + INNER_W + EPS &&
                       TILE.y + TILE.h <= INNER_Y + INNER_H + EPS,
                   "tile escaped the inset area bounds");
            expect(TILE.w <= CELL_W + EPS && TILE.h <= CELL_H + EPS, "tile exceeded its cell");

            const double EXPECTED_ASPECT = SIZES[i].w / SIZES[i].h;
            expect(near(TILE.w / TILE.h, EXPECTED_ASPECT), "tile lost its aspect ratio");

            const int INDEX       = static_cast<int>(i);
            const auto [ROW, COL] = windowGridVisualCell(INDEX, LAYOUT.cols);
            const int ROW_COUNT =
                std::min(LAYOUT.cols, static_cast<int>(SIZES.size()) - ROW * LAYOUT.cols);
            const int SLOT =
                ROW % 2 == 0 ? INDEX % LAYOUT.cols : ROW_COUNT - 1 - (INDEX % LAYOUT.cols);
            const double ROW_OFFSET =
                static_cast<double>(LAYOUT.cols - ROW_COUNT) * (CELL_W + OPTIONS.gap) / 2.0;
            const double CENTER_X =
                INNER_X + ROW_OFFSET + SLOT * (CELL_W + OPTIONS.gap) + CELL_W / 2.0;
            const double CENTER_Y = INNER_Y + ROW * (CELL_H + OPTIONS.gap) + CELL_H / 2.0;
            expect(near(TILE.x + TILE.w / 2.0, CENTER_X), "tile was not horizontally centered");
            expect(near(TILE.y + TILE.h / 2.0, CENTER_Y), "tile was not vertically centered");
        }
    }

    void testExactTilePlacement() {
        const auto LAYOUT =
            layoutWindowGrid({{100.0, 100.0}}, {10.0, 20.0, 300.0, 200.0}, {5.0, 7.0});
        expect(LAYOUT.tiles.size() == 1, "single tile layout size changed");
        expect(boxNear(LAYOUT.tiles[0], {65.0, 25.0, 190.0, 190.0}),
               "single centered tile geometry changed");

        const auto SIX = layoutWindowGrid(std::vector<SSize>(6, {100.0, 100.0}),
                                          {0.0, 0.0, 900.0, 600.0}, {0.0, 0.0});
        expect(SIX.cols == 3 && SIX.rows == 2, "six square windows layout dimensions changed");
        expect(boxNear(SIX.tiles[0], {0.0, 0.0, 300.0, 300.0}),
               "first tile did not fill the first cell");
        expect(boxNear(SIX.tiles[2], {600.0, 0.0, 300.0, 300.0}), "top row was not left-to-right");
        expect(boxNear(SIX.tiles[3], {600.0, 300.0, 300.0, 300.0}),
               "second row did not start at the right edge");
        expect(boxNear(SIX.tiles[5], {0.0, 300.0, 300.0, 300.0}),
               "second row did not end at the left edge");
    }

    void testPartialRowCentering() {
        const auto FIVE = layoutWindowGrid(std::vector<SSize>(5, {100.0, 100.0}),
                                           {0.0, 0.0, 900.0, 600.0}, {0.0, 0.0});
        expect(FIVE.cols == 3 && FIVE.rows == 2, "five square windows did not produce a 3x2 grid");
        expect(boxNear(FIVE.tiles[3], {450.0, 300.0, 300.0, 300.0}),
               "rightmost partial-row tile was not centered");
        expect(boxNear(FIVE.tiles[4], {150.0, 300.0, 300.0, 300.0}),
               "leftmost partial-row tile was not centered");
    }

    void testLayoutDegenerateInputs() {
        const auto NEGATIVE =
            layoutWindowGrid({{0.0, 0.0}, {-10.0, 40.0}}, {0.0, 0.0, 200.0, 100.0}, {-5.0, -3.0});
        expect(NEGATIVE.tiles.size() == 2, "degenerate input tile count changed");
        for (const auto& TILE : NEGATIVE.tiles) {
            expect(std::isfinite(TILE.x) && std::isfinite(TILE.y) && std::isfinite(TILE.w) &&
                       std::isfinite(TILE.h),
                   "degenerate input produced non-finite tile");
            expect(TILE.w >= 1.0 && TILE.h >= 1.0, "degenerate input produced tiny tile");
        }

        const auto ZERO_AREA = layoutWindowGrid({{640.0, 480.0}}, {0.0, 0.0, 0.0, 0.0});
        expect(ZERO_AREA.tiles.size() == 1, "zero-area layout dropped tile");
        expect(ZERO_AREA.tiles[0].w >= 1.0 && ZERO_AREA.tiles[0].h >= 1.0,
               "zero-area layout produced tiny tile");
    }

    void testSerpentineMapping() {
        expect(windowGridVisualCell(0, 3) == std::pair{0, 0}, "cell 0 changed");
        expect(windowGridVisualCell(1, 3) == std::pair{0, 1}, "cell 1 changed");
        expect(windowGridVisualCell(2, 3) == std::pair{0, 2}, "cell 2 changed");
        expect(windowGridVisualCell(3, 3) == std::pair{1, 2}, "cell 3 did not snake");
        expect(windowGridVisualCell(4, 3) == std::pair{1, 1}, "cell 4 did not snake");
        expect(windowGridVisualCell(5, 3) == std::pair{1, 0}, "cell 5 did not snake");
        expect(windowGridVisualCell(6, 3) == std::pair{2, 0}, "cell 6 did not snake back");
        expect(windowGridVisualCell(7, 3) == std::pair{2, 1}, "cell 7 did not snake back");

        expect(windowGridVisualCell(5, 3) == std::pair{1, 0}, "serpentine cell drifted");

        for (int COLS = 1; COLS <= 5; ++COLS) {
            for (int INDEX = 0; INDEX < 25; ++INDEX) {
                const auto [ROW, COL] = windowGridVisualCell(INDEX, COLS);
                expect(ROW >= 0 && COL >= 0 && COL < COLS, "visual cell out of range");
                expect(windowGridIndexForVisualCell(ROW, COL, COLS, 25) == INDEX,
                       "visual cell inverse mapping changed");
            }
        }

        expect(windowGridVisualCell(4, 0) == std::pair{4, 0},
               "zero columns was not treated as one column");
        expect(windowGridVisualCell(-1, 3) == std::pair{-1, -1},
               "negative index produced a visual cell");
        expect(windowGridIndexForVisualCell(-1, 0, 3, 6) == -1, "negative row returned an index");
        expect(windowGridIndexForVisualCell(0, -1, 3, 6) == -1,
               "negative column returned an index");
        expect(windowGridIndexForVisualCell(0, 3, 3, 6) == -1,
               "column at column count returned an index");
        expect(windowGridIndexForVisualCell(0, 0, 3, 0) == -1, "empty count returned an index");
        expect(windowGridIndexForVisualCell(1, 0, 3, 4) == -1,
               "missing final-row serpentine cell returned an index");
        expect(windowGridIndexForVisualCell(1, 2, 3, 4) == 3,
               "final-row serpentine cell mapping changed");
        expect(windowGridIndexForVisualCell(0, 0, 0, 1) == 0,
               "zero columns did not map as one column");
    }

    void testWorkspaceZoom() {
        const SBox monitor{-1920, 300, 1920, 1080};
        const SBox window{-1440, 570, 960, 540};
        const SBox tile{300, 400, 480, 270};
        expect(boxNear(workspaceZoomBox(tile, window, monitor, {0, 0, 1920, 1080}, 0),
                       {480, 270, 960, 540}),
               "zoom did not start at monitor-local window position");
        const SBox thumbnail{20, 30, 192, 108};
        expect(boxNear(workspaceZoomBox(tile, window, monitor, thumbnail, 0), {68, 57, 96, 54}),
               "foreign workspace zoom missed its thumbnail");
        expect(boxNear(workspaceZoomBox(tile, window, monitor, thumbnail, 0.5),
                       {184, 228.5, 288, 162}),
               "zoom midpoint distorted the preview");
        expect(boxNear(workspaceZoomBox(tile, window, monitor, thumbnail, 1), tile),
               "zoom did not settle at the grid tile");
        expect(boxNear(workspaceZoomBox(tile, window, {}, thumbnail, 0), tile),
               "lost monitor did not fall back to grid");
    }

    void testWrappedSelection() {
        expect(windowGridMoveSelection(0, 4, 10, -1, 0, true) == 3, "wrap left");
        expect(windowGridMoveSelection(4, 4, 10, 1, 0, true) == 7, "wrap reversed row");
        expect(windowGridMoveSelection(8, 4, 10, -1, 0, true) == 9, "wrap short row");
        expect(windowGridMoveSelection(5, 4, 6, -1, 0, true) == 4, "wrap reversed short row");
        expect(windowGridMoveSelection(0, 4, 10, 0, -1, true) == 8, "wrap up to nearest tile");
        expect(windowGridMoveSelection(9, 4, 10, 0, 1, true) == 2, "wrap down from centered row");
        expect(windowGridMoveSelection(0, 1, 1, 0, -1, true) == 0, "single window wrap");
        expect(windowGridMoveSelection(0, 1, 0, 0, 1, true) == -1, "empty grid wrap");
    }

    void testSelectionMovement() {
        // 3 cols, 6 windows: row 0 is [0,1,2], row 1 is [5,4,3] visually.
        expect(windowGridMoveSelection(0, 3, 6, 1, 0) == 1, "move right from 0 failed");
        expect(windowGridMoveSelection(1, 3, 6, 1, 0) == 2, "move right from 1 failed");
        expect(windowGridMoveSelection(2, 3, 6, 1, 0) == 2, "right boundary wrapped");
        expect(windowGridMoveSelection(0, 3, 6, -1, 0) == 0, "left boundary wrapped");
        expect(windowGridMoveSelection(0, 3, 6, 0, 1) == 5, "down from 0 did not snake");
        expect(windowGridMoveSelection(5, 3, 6, 0, -1) == 0, "up from 5 did not snake");
        expect(windowGridMoveSelection(1, 3, 6, 0, 1) == 4, "down from 1 did not snake");
        expect(windowGridMoveSelection(4, 3, 6, 0, -1) == 1, "up from 4 did not snake");
        expect(windowGridMoveSelection(0, 3, 6, 0, -1) == 0, "top boundary wrapped");
        expect(windowGridMoveSelection(5, 3, 6, 0, 1) == 5, "bottom boundary wrapped");
        expect(windowGridMoveSelection(2, 3, 6, 0, 1) == 3, "down from 2 did not land on 3");
        expect(windowGridMoveSelection(3, 3, 6, 0, -1) == 2, "up from 3 did not land on 2");
        expect(windowGridMoveSelection(0, 3, 6, 0, 0) == 0, "zero move changed selection");

        // The only tile in the final row is centered below index 1.
        expect(windowGridMoveSelection(0, 3, 4, 0, 1) == 3,
               "missing down target did not fall back to last window");
        expect(windowGridMoveSelection(2, 3, 4, 0, 1) == 3, "down into partial row target failed");
        expect(windowGridMoveSelection(3, 3, 4, 0, -1) == 1, "up from partial row failed");
        expect(windowGridMoveSelection(8, 4, 10, 0, -1) == 6, "up from centered third row failed");
        expect(windowGridMoveSelection(3, 3, 4, -1, 0) == 3,
               "left into missing partial-row cell did not stay at last window");

        expect(windowGridMoveSelection(-1, 3, 6, 0, 0) == 0,
               "invalid selection was not normalized to 0");
        expect(windowGridMoveSelection(99, 3, 6, 0, 0) == 0,
               "out-of-range selection was not normalized to 0");
        expect(windowGridMoveSelection(0, 0, 6, 1, 0) == 0,
               "zero columns allowed horizontal movement");
        expect(windowGridMoveSelection(0, 0, 6, 0, 1) == 1,
               "zero columns did not navigate as one column");
        expect(windowGridMoveSelection(0, 3, 0, 1, 0) == -1, "empty count did not return -1");
        expect(windowGridMoveSelection(0, 2, 6, 1000000, -1000000) == 1,
               "large deltas did not clamp to a valid selection");
    }

    void testHitTesting() {
        const auto SINGLE =
            layoutWindowGrid({{100.0, 100.0}}, {10.0, 20.0, 300.0, 200.0}, {5.0, 0.0});
        expect(windowGridIndexAt(SINGLE, {65.0, 25.0}) == 0, "tile top-left edge did not hit");
        expect(windowGridIndexAt(SINGLE, {160.0, 120.0}) == 0, "tile center did not hit");
        expect(windowGridIndexAt(SINGLE, {254.999, 214.999}) == 0,
               "tile interior edge did not hit");
        expect(windowGridIndexAt(SINGLE, {255.0, 120.0}) == -1, "tile right edge was included");
        expect(windowGridIndexAt(SINGLE, {160.0, 215.0}) == -1, "tile bottom edge was included");
        expect(windowGridIndexAt(SINGLE, {64.999, 100.0}) == -1, "point left of tile hit");
        expect(windowGridIndexAt(SINGLE, {20.0, 30.0}) == -1, "empty area hit");

        const auto GRID = layoutWindowGrid(std::vector<SSize>(4, {100.0, 100.0}),
                                           {0.0, 0.0, 400.0, 400.0}, {10.0, 20.0});
        expect(GRID.cols == 2 && GRID.rows == 2, "hit test grid dimensions changed");
        expect(windowGridIndexAt(GRID, {100.0, 100.0}) == 0, "grid index 0 center missed");
        expect(windowGridIndexAt(GRID, {300.0, 100.0}) == 1, "grid index 1 center missed");
        expect(windowGridIndexAt(GRID, {300.0, 300.0}) == 2, "grid index 2 (snaked) center missed");
        expect(windowGridIndexAt(GRID, {100.0, 300.0}) == 3, "grid index 3 (snaked) center missed");
        expect(windowGridIndexAt(GRID, {200.0, 95.0}) == -1, "horizontal gap was hit");
        expect(windowGridIndexAt(GRID, {100.0, 190.0}) == -1, "vertical gap was hit");
        expect(windowGridIndexAt(GRID, {-1.0, 100.0}) == -1, "negative point was hit");
        expect(windowGridIndexAt(GRID, {400.0, 400.0}) == -1, "far corner was hit");
    }

    void testQueryFiltering() {
        expect(queryTokens("  TERminal\tBuild\n") == std::vector<std::string>{"terminal", "build"},
               "query tokenization changed");
        expect(queryTokens("one   two\tthree\nfour").size() == 4,
               "query tokenization dropped tokens");
        expect(queryTokens("").empty(), "empty query produced tokens");
        expect(queryTokens(" \t\n\r ").empty(), "blank query produced tokens");

        const auto TOKENS = queryTokens("  TERminal\tBuild\n");
        expect(matchesQuery("build log terminal", TOKENS), "token order affected matching");
        expect(matchesQuery("terminal rebuild", TOKENS), "substring matching failed");
        expect(!matchesQuery("terminal", TOKENS), "missing token still matched");
        expect(!matchesQuery("browser build", TOKENS), "partial token set matched");
        expect(matchesQuery("", queryTokens(" \t\n")), "blank query excluded a window");
        expect(matchesQuery("anything", {}), "empty token list excluded a window");
        expect(!matchesQuery("anything", queryTokens("missing")),
               "missing token matched an empty-ish string");

        const auto UTF8_TOKENS = queryTokens("Résumé 😀 日本語");
        expect(UTF8_TOKENS == std::vector<std::string>{"résumé", "😀", "日本語"},
               "UTF-8 query tokenization changed");
        expect(matchesQuery("résumé 😀 terminal 日本語", UTF8_TOKENS),
               "UTF-8 query did not match UTF-8 text");
        expect(!matchesQuery("resume terminal", UTF8_TOKENS),
               "UTF-8 query matched accented text without accents");
        expect(matchesQuery("résumé 😀", queryTokens("résumé 😀")),
               "round-tripped UTF-8 query did not match");
        expect(matchesQuery("中文标题", queryTokens("中文")), "CJK query did not match");
        expect(queryTokens("CAFÉ") == std::vector<std::string>{"cafÉ"},
               "non-ASCII uppercase was modified by bytewise lowercase");
    }

    void testStableGrouping() {
        expect(stableGroupOrder({}).empty(), "empty grouping was not empty");
        expect(stableGroupOrder({"B", "A", "B", "C", "A"}) ==
                   std::vector<std::size_t>{0, 2, 1, 4, 3},
               "grouping changed first-seen group or within-group order");
        expect(stableGroupOrder({"x", "y", "z"}) == std::vector<std::size_t>{0, 1, 2},
               "unique grouping reordered entries");
        expect(stableGroupOrder({"same", "same", "same"}) == std::vector<std::size_t>{0, 1, 2},
               "single group reordered entries");
        expect(stableGroupOrder({"", "a", "", "b"}) == std::vector<std::size_t>{0, 2, 1, 3},
               "empty group key was not grouped stably");
        expect(stableGroupOrder({"app:a", "app:b", "app:a", "app:c", "app:b", "app:c"}) ==
                   std::vector<std::size_t>{0, 2, 1, 4, 3, 5},
               "multi-group order changed");
    }
}

int main() {
    testEmptyLayout();
    testLayoutDimensions();
    testDenseLayouts();
    testMruOrder();
    testLayoutInvariantsAndAspect();
    testExactTilePlacement();
    testPartialRowCentering();
    testLayoutDegenerateInputs();
    testSerpentineMapping();
    testSelectionMovement();
    testWrappedSelection();
    testWorkspaceZoom();
    testHitTesting();
    testQueryFiltering();
    testStableGrouping();

    std::cout << "Window grid tests passed\n";
    return 0;
}
