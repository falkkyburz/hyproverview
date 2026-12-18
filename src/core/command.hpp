#pragma once

#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>

namespace Hypro {
    enum class EDefaultAction : std::uint8_t {
        SELECT,
        BRING,
        BRING_REPLACE,
    };

    struct SWindowOverviewOptions {
        bool           includeCurrentWorkspace = true;
        bool           startInFilterMode       = false;
        EDefaultAction defaultAction           = EDefaultAction::SELECT;
        bool           onlyCurrentWorkspace    = false;
        std::string    initialQuery;

        bool acceptsWorkspace(bool current) const {
            return current ? includeCurrentWorkspace : !onlyCurrentWorkspace;
        }
    };

    enum class EOverviewAction : std::uint8_t {
        TOGGLE,
        OPEN,
        CLOSE,
        SELECT,
        BRING,
        BRING_REPLACE,
        TOGGLE_FILTER,
    };

    struct SOverviewCommand {
        EOverviewAction        action = EOverviewAction::TOGGLE;
        SWindowOverviewOptions options;
    };

    // Lowercases, trims, and maps '_' to '-'.
    std::string                    normalizedCommandToken(std::string_view token);

    std::optional<EOverviewAction> parseOverviewAction(std::string_view token);
    std::optional<EDefaultAction>  parseDefaultAction(std::string_view token);

    // Parses the hyproverview:overview dispatcher argument.
    std::expected<SOverviewCommand, std::string> parseOverviewCommand(std::string_view arg);
}
