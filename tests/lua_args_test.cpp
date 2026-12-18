#include "lua_args.hpp"

#include <cassert>
#include <memory>

int main() {
    const std::unique_ptr<lua_State, decltype(&lua_close)> state(luaL_newstate(), lua_close);
    auto*                                                  L = state.get();
    assert(L);
    const auto parse = [L](const char* fields) {
        lua_settop(L, 0);
        const auto source = std::string("return {") + fields + "}";
        assert(luaL_dostring(L, source.c_str()) == LUA_OK);
        return Hypro::readOverviewCommand(L, 1);
    };

    auto command = parse("action='open', only_current_workspace=true");
    assert(command && command->options.onlyCurrentWorkspace &&
           command->options.includeCurrentWorkspace && !command->options.startInFilterMode);

    command = parse("filter_mode=true, only_current_workspace=true, default_action='bring'");
    assert(command && command->options.startInFilterMode && command->options.onlyCurrentWorkspace &&
           command->options.defaultAction == Hypro::EDefaultAction::BRING);

    command = parse("action='open'");
    assert(command && !command->options.onlyCurrentWorkspace &&
           !command->options.startInFilterMode &&
           command->options.defaultAction == Hypro::EDefaultAction::SELECT);

    // The query always starts empty; removed option is rejected.
    assert(!parse("initial_query='firefox'"));
    assert(!parse("only_current_workspace='yes'"));
    assert(!parse("only_current_workspace=true, exclude_current_workspace=true"));
    assert(!parse("include_current_workspace=false, only_current_workspace=true"));
    assert(parse("only_current_workspace=false, exclude_current_workspace=true"));
}
