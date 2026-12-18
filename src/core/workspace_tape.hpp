#pragma once

#include "types.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace Hypro {
    enum class ETapeEdge {
        TOP,
        BOTTOM,
        LEFT,
        RIGHT
    };
    ETapeEdge tapeEdge(std::string_view position);

    struct SWorkspaceTapeItem {
        std::string key;
        std::string label;
        bool        active      = false;
        bool        special     = false;
        bool        placeholder = false;
        double      sourceAspect = 0.0; // fall back to the overview monitor
    };

    struct SWorkspaceTapeOptions {
        double marginX      = 24.0;
        double gap          = 12.0;
        double height       = 96.0;
        double minTileWidth = 1.0;
        double maxTileWidth = 1e9;
    };

    struct SWorkspaceTapeLayout {
        std::vector<SBox> tiles; // monitor-local logical coordinates, scroll applied
        double            tileWidth    = 0.0;
        double            tileHeight   = 0.0;
        double            contentWidth = 0.0;
        double            maxScroll    = 0.0;
        double            scrollOffset = 0.0;
        bool              vertical     = false;
        SBox              gridArea;
    };

    SWorkspaceTapeLayout layoutWorkspaceTape(const std::vector<SWorkspaceTapeItem>& items,
                                             double viewportWidth, double top, double monitorAspect,
                                             const SWorkspaceTapeOptions& options      = {},
                                             double                       scrollOffset = 0.0);
    SWorkspaceTapeLayout layoutMonitorTape(std::vector<SWorkspaceTapeItem> items, SSize monitor,
                                           ETapeEdge edge, const SWorkspaceTapeOptions& options,
                                           double scroll);
    int                  workspaceTapeIndexAt(const SWorkspaceTapeLayout& layout, SPoint point);
    int    moveWorkspaceTapeSelection(int current, int count, int delta, bool wrap = false);
    void   ensureWorkspaceTapeSelectionVisible(int selected, int count,
                                               const SWorkspaceTapeLayout& layout,
                                               double&                     scrollOffset);
    double clampWorkspaceTapeScroll(double scrollOffset, const SWorkspaceTapeLayout& layout);
}
