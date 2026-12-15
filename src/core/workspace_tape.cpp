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

        layout.contentWidth = MARGIN * 2.0 + layout.tileWidth * static_cast<double>(COUNT) +
            GAP * static_cast<double>(COUNT - 1);
        layout.maxScroll = std::max(0.0, layout.contentWidth - VIEWPORT_W);

        const double SCROLL = clampWorkspaceTapeScroll(scrollOffset, layout);
        double       x      = layout.contentWidth <= VIEWPORT_W ?
            (VIEWPORT_W - layout.contentWidth) / 2.0 + MARGIN :
            MARGIN - SCROLL;
        layout.tiles.reserve(COUNT);
        for (size_t i = 0; i < COUNT; ++i) {
            layout.tiles.push_back({x, top, layout.tileWidth, layout.tileHeight});
            x += layout.tileWidth + GAP;
        }

        return layout;
    }

    int workspaceTapeIndexAt(const SWorkspaceTapeLayout& layout, SPoint point) {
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
        if (TILE.x < 0.0)
            scrollOffset += TILE.x;
        else if (TILE.x + TILE.w > VIEWPORT_W)
            scrollOffset += TILE.x + TILE.w - VIEWPORT_W;

        scrollOffset = clampWorkspaceTapeScroll(scrollOffset, layout);
    }
}
