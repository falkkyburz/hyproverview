#include "workspace_tape.hpp"

#include <algorithm>
#include <cmath>

namespace Hypro {
    namespace {
        double nonNegative(double value) {
            if (!std::isfinite(value) || value < 0.0)
                return 0.0;
            return value;
        }

        double clampToRange(double value, double low, double high) {
            if (low > high)
                std::swap(low, high);
            return std::clamp(value, low, high);
        }
    }

    SWorkspaceTapeLayout layoutWorkspaceTape(const std::vector<SWorkspaceTapeItem>& items,
                                             double viewportWidth, double top, double monitorAspect,
                                             const SWorkspaceTapeOptions& options,
                                             double                       scrollOffset) {
        SWorkspaceTapeLayout layout;
        layout.tileHeight = nonNegative(options.height);

        const double ASPECT =
            std::isfinite(monitorAspect) && monitorAspect > 0.0 ? monitorAspect : 0.0;
        if (ASPECT > 0.0) {
            const double RAW_W = layout.tileHeight * ASPECT;
            layout.tileWidth   = clampToRange(RAW_W, options.minTileWidth, options.maxTileWidth);
            // Preserve the monitor's aspect ratio even when explicit clamps are configured.
            if (layout.tileWidth > 0.0)
                layout.tileHeight = layout.tileWidth / ASPECT;
        } else {
            layout.tileWidth =
                clampToRange(options.minTileWidth, options.minTileWidth, options.maxTileWidth);
        }

        const double MARGIN     = nonNegative(options.marginX);
        const double GAP        = nonNegative(options.gap);
        const double VIEWPORT_W = nonNegative(viewportWidth);
        const size_t COUNT      = items.size();

        if (COUNT == 0) {
            layout.contentWidth = 0.0;
            layout.maxScroll    = 0.0;
            return layout;
        }

        layout.tiles.reserve(COUNT);
        double x = MARGIN;
        for (const auto& item : items) {
            const double width = nonNegative(item.sourceAspect) > 0 ?
                clampToRange(layout.tileHeight * item.sourceAspect, options.minTileWidth,
                             options.maxTileWidth) :
                layout.tileWidth;
            layout.tiles.push_back({x, top, width, layout.tileHeight});
            x += width + GAP;
        }
        layout.contentWidth = x - GAP + MARGIN;
        layout.maxScroll    = std::max(0.0, layout.contentWidth - VIEWPORT_W);
        layout.scrollOffset = clampWorkspaceTapeScroll(scrollOffset, layout);
        const double offset =
            std::max(0.0, (VIEWPORT_W - layout.contentWidth) / 2) - layout.scrollOffset;
        for (auto& tile : layout.tiles)
            tile.x += offset;

        return layout;
    }

    int workspaceTapeIndexAt(const SWorkspaceTapeLayout& layout, SPoint point) {
        if (layout.maxScroll > 0 &&
            (point.x < 0 || point.x >= layout.contentWidth - layout.maxScroll))
            return -1;
        for (size_t i = 0; i < layout.tiles.size(); ++i) {
            if (layout.tiles[i].contains(point))
                return static_cast<int>(i);
        }
        return -1;
    }

    int moveWorkspaceTapeSelection(int current, int count, int delta, bool wrap) {
        if (count <= 0)
            return -1;

        if (current < 0) {
            if (delta > 0)
                return 0;
            if (delta < 0)
                return count - 1;
            return -1;
        }

        if (current >= count)
            current = count - 1;

        int next = current + delta;
        if (wrap)
            next = ((next % count) + count) % count;
        else
            next = std::clamp(next, 0, count - 1);
        return next;
    }

    double clampWorkspaceTapeScroll(double scrollOffset, const SWorkspaceTapeLayout& layout) {
        if (!(layout.maxScroll > 0.0) || !std::isfinite(layout.maxScroll))
            return 0.0;
        if (!std::isfinite(scrollOffset))
            return 0.0;
        return std::clamp(scrollOffset, 0.0, layout.maxScroll);
    }

    void ensureWorkspaceTapeSelectionVisible(int selected, int count,
                                             const SWorkspaceTapeLayout& layout,
                                             double&                     scrollOffset) {
        scrollOffset = clampWorkspaceTapeScroll(scrollOffset, layout);

        if (selected < 0 || selected >= count || selected >= static_cast<int>(layout.tiles.size()))
            return;
        if (!(layout.maxScroll > 0.0))
            return;

        // maxScroll = contentWidth - viewportWidth, so the latter is recoverable.
        const double VIEWPORT_W = layout.contentWidth - layout.maxScroll;
        if (!(VIEWPORT_W > 0.0))
            return;

        const SBox& TILE = layout.tiles[static_cast<size_t>(selected)];
        // Match WorkspaceMiniStripLayout: center the selection unless that
        // would leave empty space beyond the first or last workspace.
        scrollOffset = clampWorkspaceTapeScroll(
            layout.scrollOffset + TILE.middle().x - VIEWPORT_W / 2, layout);
    }
}
