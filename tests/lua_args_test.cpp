#include "lua_args.hpp"
#include "core/window_grid.hpp"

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

    auto command =
        parse("action='open', initial_query='  Editor  büro  ', only_current_workspace=true");
    assert(command && command->options.initialQuery == "  Editor  büro  ");
    assert(command->options.startInFilterMode && command->options.onlyCurrentWorkspace);
    const auto tokens = Hypro::queryTokens(command->options.initialQuery);
    assert(Hypro::matchesQuery("editor notes name:büro", tokens));
    assert(!Hypro::matchesQuery("editor notes 42", tokens));
    assert(!Hypro::matchesQuery("terminal name:büro", tokens));

    command = parse("initial_query='editor 42', filter_mode=false");
    assert(command && !command->options.startInFilterMode);
    assert(
        Hypro::matchesQuery("editor work 42", Hypro::queryTokens(command->options.initialQuery)));
    command = parse("action='open'");
    assert(command && command->options.initialQuery.empty() && !command->options.startInFilterMode);
    assert(!parse("initial_query=42"));
    assert(!parse("initial_query='bad\\255'"));
    assert(!parse("initial_query='two\\nlines'"));
    assert(!parse("initial_query='hidden\\0suffix'"));
    assert(!parse("only_current_workspace='yes'"));
    assert(!parse("only_current_workspace=true, exclude_current_workspace=true"));
    assert(!parse("include_current_workspace=false, only_current_workspace=true"));
    assert(parse("only_current_workspace=false, exclude_current_workspace=true"));
}
