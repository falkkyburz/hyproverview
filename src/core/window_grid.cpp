#include "window_grid.hpp"

#include "strings.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Hypro {
    namespace {
        constexpr double MIN_AREA_SIZE   = 1.0;
        constexpr double MIN_WINDOW_SIZE = 1.0;
    }

    SWindowGridLayout layoutWindowGrid(const std::vector<SSize>& windowSizes, SBox area,
                                       const SWindowGridOptions& options) {
        SWindowGridLayout layout;

        if (windowSizes.empty())
            return layout;

        const int    count = static_cast<int>(windowSizes.size());
        const double margin =
            std::clamp(options.margin, 0.0, std::max(0.0, std::min(area.w, area.h) / 4));
        const double areaW = std::max(MIN_AREA_SIZE, area.w - margin * 2);
        const double areaH = std::max(MIN_AREA_SIZE, area.h - margin * 2);
        int          cols = 1, rows = count;
        double       gap = 0, cellW = 1, cellH = 1, best = -1;

        // Maximize actual preview area. Only the narrowest grid for each row
        // count can win, so jump over equal quotients (O(sqrt(n)) shapes).
        for (int c = 1; c <= count;) {
            const int    r = 1 + (count - 1) / c;
            const double g =
                std::max(0.0, std::min({options.gap, areaW / (4.0 * c), areaH / (4.0 * r)}));
            const double w     = (areaW - g * (c - 1)) / c;
            const double h     = (areaH - g * (r - 1)) / r;
            double       score = 0;
            for (const auto& size : windowSizes) {
                const double aspect = std::max(1.0, size.w) / std::max(1.0, size.h);
                score += std::min(w * w / aspect, h * h * aspect);
            }
            if (score > best || (score == best && c * r < cols * rows)) {
                best  = score;
                cols  = c;
                rows  = r;
                gap   = g;
                cellW = w;
                cellH = h;
            }
            if (r == 1)
                break;
            c = 1 + (count - 1) / (r - 1);
        }

        layout.cols = cols;
        layout.rows = rows;
        layout.tiles.reserve(windowSizes.size());

        for (std::size_t i = 0; i < windowSizes.size(); ++i) {
            const int INDEX      = static_cast<int>(i);
            const int ROW        = INDEX / cols;
            const int COL_IN_ROW = INDEX % cols;
            const int ROW_COUNT = std::min(cols, static_cast<int>(windowSizes.size()) - ROW * cols);
            // Keep serpentine order within a row, but center an incomplete final row.
            const int    SLOT       = ROW % 2 == 0 ? COL_IN_ROW : ROW_COUNT - 1 - COL_IN_ROW;
            const double ROW_OFFSET = static_cast<double>(cols - ROW_COUNT) * (cellW + gap) / 2.0;
            const auto&  winSize    = windowSizes[i];
            const double scale      = std::min(cellW / std::max(MIN_WINDOW_SIZE, winSize.w),
                                               cellH / std::max(MIN_WINDOW_SIZE, winSize.h));
            const double w          = std::max(MIN_WINDOW_SIZE, winSize.w * scale);
            const double h          = std::max(MIN_WINDOW_SIZE, winSize.h * scale);
            const double x =
                area.x + margin + ROW_OFFSET + SLOT * (cellW + gap) + (cellW - w) / 2.0;
            const double y = area.y + margin + ROW * (cellH + gap) + (cellH - h) / 2.0;

            layout.tiles.push_back({x, y, w, h});
        }

        return layout;
    }

    std::pair<int, int> windowGridVisualCell(int index, int cols) {
        if (index < 0)
            return {-1, -1};

        cols = std::max(1, cols);

        const int row      = index / cols;
        const int colInRow = index % cols;
        const int col      = row % 2 == 0 ? colInRow : cols - 1 - colInRow;

        return {row, col};
    }

    int windowGridIndexForVisualCell(int row, int col, int cols, int count) {
        if (count <= 0 || row < 0 || col < 0)
            return -1;

        cols = std::max(1, cols);

        if (col >= cols)
            return -1;

        const int       colInRow = row % 2 == 0 ? col : cols - 1 - col;
        const long long index    = static_cast<long long>(row) * cols + colInRow;

        if (index < 0 || index >= count)
            return -1;

        return static_cast<int>(index);
    }

    int windowGridMoveSelection(int selectedIndex, int cols, int count, int dx, int dy, bool wrap) {
        if (count <= 0)
            return -1;

        cols = std::max(1, cols);

        if (selectedIndex < 0 || selectedIndex >= count)
            selectedIndex = 0;

        const auto [row, col] = windowGridVisualCell(selectedIndex, cols);
        const int maxRow      = (count - 1) / cols;
        const auto wrapIndex   = [](long long value, int size) {
            return static_cast<int>((value % size + size) % size);
        };
        const long long targetRow = static_cast<long long>(row) + dy;
        const int newRow = wrap ? wrapIndex(targetRow, maxRow + 1) :
                                  static_cast<int>(std::clamp<long long>(targetRow, 0, maxRow));
        // Mirror the centered short row used in layout, including odd rows.
        const int       missing = cols - (count - maxRow * cols);
        const int       shift   = maxRow % 2 ? -missing / 2 : missing / 2;
        const long long visual  = static_cast<long long>(col) + dx + (row == maxRow ? shift : 0);
        const int       first   = newRow == maxRow && maxRow % 2 ? missing : 0;
        const int       last    = cols - 1 - (newRow == maxRow && !(maxRow % 2) ? missing : 0);
        const auto      target  = visual - (newRow == maxRow ? shift : 0);
        // Vertical movement into a short row still chooses its nearest tile.
        const int next = wrap && dx != 0 ? first + wrapIndex(target - first, last - first + 1) :
                                           std::clamp<long long>(target, first, last);
        return windowGridIndexForVisualCell(newRow, next, cols, count);
    }

    SBox workspaceZoomBox(SBox tile, SBox window, SBox sourceMonitor, SBox viewport,
                          double progress) {
        if (sourceMonitor.w <= 0 || sourceMonitor.h <= 0 || window.w <= 0 || window.h <= 0 ||
            viewport.w <= 0 || viewport.h <= 0)
            return tile;
        const double scale = std::min(viewport.w / sourceMonitor.w, viewport.h / sourceMonitor.h);
        const double x     = viewport.middle().x + (window.x - sourceMonitor.middle().x) * scale;
        const double y     = viewport.middle().y + (window.y - sourceMonitor.middle().y) * scale;
        const double t     = std::clamp(progress, 0.0, 1.0);
        return {std::lerp(x, tile.x, t), std::lerp(y, tile.y, t),
                std::lerp(window.w * scale, tile.w, t), std::lerp(window.h * scale, tile.h, t)};
    }

    int windowGridIndexAt(const SWindowGridLayout& layout, SPoint point) {
        for (std::size_t i = 0; i < layout.tiles.size(); ++i) {
            if (layout.tiles[i].contains(point))
                return static_cast<int>(i);
        }

        return -1;
    }

    std::vector<std::string> queryTokens(const std::string& query) {
        std::vector<std::string> result;
        std::stringstream        stream(lowercase(query));
        std::string              token;

        while (stream >> token)
            result.push_back(std::move(token));

        return result;
    }

    bool matchesQuery(const std::string& searchableLower, const std::vector<std::string>& tokens) {
        return std::ranges::all_of(tokens, [&searchableLower](const std::string& token) {
            return searchableLower.find(token) != std::string::npos;
        });
    }

    void CMruOrder::remember(uint64_t id) {
        ranks.try_emplace(id, ranks.size());
    }

    int CMruOrder::previous(const std::vector<uint64_t>& ids,
                            std::optional<uint64_t>      current) const {
        int  selected = -1;
        auto best     = ranks.size();
        for (std::size_t i = 0; i < ids.size(); ++i) {
            if (ids[i] == current)
                continue;
            const auto it   = ranks.find(ids[i]);
            const auto rank = it == ranks.end() ? ranks.size() : it->second;
            if (selected < 0 || rank < best) {
                best     = rank;
                selected = static_cast<int>(i);
            }
        }
        return selected >= 0 || ids.empty() ? selected : 0;
    }

    std::vector<std::size_t> CMruOrder::order(const std::vector<uint64_t>& ids) {
        // Windows first seen after opening go at the end, in discovery order.
        for (const auto id : ids)
            remember(id);
        std::vector<std::size_t> indices(ids.size());
        std::iota(indices.begin(), indices.end(), 0);
        std::ranges::sort(indices, {}, [&](std::size_t i) { return ranks.at(ids[i]); });
        return indices;
    }

    std::vector<std::size_t> stableGroupOrder(const std::vector<std::string>& keys) {
        std::unordered_map<std::string, std::size_t> groupIndices;
        std::vector<std::vector<std::size_t>>        groups;

        for (std::size_t i = 0; i < keys.size(); ++i) {
            const auto [it, inserted] = groupIndices.try_emplace(keys[i], groups.size());
            if (inserted)
                groups.emplace_back();
            groups[it->second].push_back(i);
        }

        std::vector<std::size_t> order;
        order.reserve(keys.size());
        for (const auto& group : groups)
            order.insert(order.end(), group.begin(), group.end());

        return order;
    }
}
