#pragma once

#include "types.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <string>
#include <utility>
#include <vector>

namespace Hypro {
    struct SWindowGridOptions {
        double margin = 0.0;
        double gap    = 0.0;
    };

    struct SWindowGridLayout {
        int               cols = 1;
        int               rows = 1;
        std::vector<SBox> tiles;
    };

    SWindowGridLayout   layoutWindowGrid(const std::vector<SSize>& windowSizes, SBox area,
                                         const SWindowGridOptions& options = {});
    std::pair<int, int> windowGridVisualCell(int index, int cols);
    int                 windowGridIndexForVisualCell(int row, int col, int cols, int count);
    int  windowGridMoveSelection(int selectedIndex, int cols, int count, int dx, int dy,
                                 bool wrap = false);
    int windowGridIndexAt(const SWindowGridLayout& layout, SPoint point);
    SBox workspaceZoomBox(SBox tile, SBox window, SBox sourceMonitor, SBox viewport,
                          double progress);

    std::vector<std::string> queryTokens(const std::string& query);
    bool matchesQuery(const std::string& searchableLower, const std::vector<std::string>& tokens);
    std::vector<std::size_t> stableGroupOrder(const std::vector<std::string>& keys);

    // One snapshot per overview. IDs avoid keeping closed windows alive.
    class CMruOrder {
      public:
        void                     remember(uint64_t id);
        std::vector<std::size_t> order(const std::vector<uint64_t>& ids);
        int previous(const std::vector<uint64_t>& ids, std::optional<uint64_t> current) const;

      private:
        std::unordered_map<uint64_t, std::size_t> ranks;
    };
}
