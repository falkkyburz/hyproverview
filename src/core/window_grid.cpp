#include "window_grid.hpp"

#include "strings.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Hypro {
    namespace {
        constexpr double MIN_AREA_SIZE   = 1.0;
        constexpr double MIN_WINDOW_SIZE = 1.0;
        constexpr double MIN_ASPECT      = 0.1;
    }

    SWindowGridLayout layoutWindowGrid(const std::vector<SSize>& windowSizes, SBox area,
                                       const SWindowGridOptions& options) {
        SWindowGridLayout layout;

        if (windowSizes.empty())
            return layout;

        const double count  = static_cast<double>(windowSizes.size());
        const double aspect = std::max(MIN_ASPECT, area.w / std::max(MIN_AREA_SIZE, area.h));
        int          cols   = std::max(1, static_cast<int>(std::ceil(std::sqrt(count * aspect))));
        int          rows   = std::max(1, static_cast<int>(std::ceil(count / std::max(1, cols))));

        while (cols > 1 && (cols - 1) * rows >= static_cast<int>(windowSizes.size()))
            --cols;

        rows = std::max(1, static_cast<int>(std::ceil(count / std::max(1, cols))));

        layout.cols = cols;
        layout.rows = rows;
        layout.tiles.reserve(windowSizes.size());

        const double margin = std::max(0.0, options.margin);
        const double gap    = std::max(0.0, options.gap);
        const double areaW  = std::max(MIN_AREA_SIZE, area.w - margin * 2.0);
        const double areaH  = std::max(MIN_AREA_SIZE, area.h - margin * 2.0);
        const double cellW  = std::max(MIN_AREA_SIZE, (areaW - gap * (cols - 1)) / cols);
        const double cellH  = std::max(MIN_AREA_SIZE, (areaH - gap * (rows - 1)) / rows);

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

    int windowGridMoveSelection(int selectedIndex, int cols, int count, int dx, int dy) {
        if (count <= 0)
            return -1;

        cols = std::max(1, cols);

        if (selectedIndex < 0 || selectedIndex >= count)
            selectedIndex = 0;

        const auto [row, col] = windowGridVisualCell(selectedIndex, cols);
        const int maxRow      = (count - 1) / cols;
        const int newCol =
            static_cast<int>(std::clamp<long long>(static_cast<long long>(col) + dx, 0, cols - 1));
        const int newRow =
            static_cast<int>(std::clamp<long long>(static_cast<long long>(row) + dy, 0, maxRow));
        int next = windowGridIndexForVisualCell(newRow, newCol, cols, count);

        if (next < 0)
            next = count - 1;

        return next;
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
