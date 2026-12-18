#include "lua_api.hpp"

#include <expected>
#include <string>
#include <utility>

#include "lua_args.hpp"
#include "dispatcher.hpp"
#include "ui/overview.hpp"

int luaHyproNavigate(lua_State* L) {
    const std::string_view direction = luaL_checkstring(L, 1);
    const auto             overview  = Overview::controller().active();
    if (!overviewActive() || overview->isClosing() || overview->isSuspended())
        return 0;
    if (direction == "left")
        overview->moveSelection(-1, 0);
    else if (direction == "right")
        overview->moveSelection(1, 0);
    else if (direction == "up")
        overview->moveSelection(0, -1);
    else if (direction == "down")
        overview->moveSelection(0, 1);
    else if (direction == "workspace_left")
        overview->moveWorkspaceSelection(-1);
    else if (direction == "workspace_right")
        overview->moveWorkspaceSelection(1);
    else if (direction == "accept")
        overview->close(true);
    else if (direction == "close")
        overview->close(false);
    else
        return luaL_argerror(L, 1,
                             "expected left, right, up, down, workspace_left, workspace_right, "
                             "accept or close");
    return 0;
}

int luaHyproOverview(lua_State* L) {
    return Hypro::luaBoundary(L, [](lua_State* L) -> std::expected<void, std::string> {
        const auto COMMAND = Hypro::readOverviewCommand(L, 1);
        if (!COMMAND)
            return std::unexpected(COMMAND.error());

        auto result = runHyproCommand(*COMMAND);
        if (!result.success)
            return std::unexpected(std::move(result.error));
        return {};
    });
}

int luaHyproConfigure(lua_State* L) {
    return Hypro::luaBoundary(L, [](lua_State* L) -> std::expected<void, std::string> {
        auto overrides = Hypro::readKeyOverrides(L, 1);
        if (!overrides)
            return std::unexpected(std::move(overrides.error()));

        Hypro::keyOverrides().configure(std::move(*overrides));
        return {};
    });
}
