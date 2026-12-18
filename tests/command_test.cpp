#include "core/command.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using Hypro::EDefaultAction;
using Hypro::EOverviewAction;
using Hypro::parseDefaultAction;
using Hypro::parseOverviewAction;
using Hypro::parseOverviewCommand;
using Hypro::SOverviewCommand;

static void expect(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

static void testNormalization() {
    expect(Hypro::normalizedCommandToken("  ToGgLe_FiLtEr \t") == "toggle-filter",
           "token normalization failed");
    expect(Hypro::normalizedCommandToken("") == "", "empty token normalization failed");
    expect(Hypro::normalizedCommandToken("A_B__C") == "a-b--c",
           "underscores were not mapped individually");
}

static void testTokenParsers() {
    const std::vector<std::pair<std::string_view, EOverviewAction>> ACTIONS = {
        {"toggle", EOverviewAction::TOGGLE},
        {"open", EOverviewAction::OPEN},
        {"show", EOverviewAction::OPEN},
        {"on", EOverviewAction::OPEN},
        {"close", EOverviewAction::CLOSE},
        {"off", EOverviewAction::CLOSE},
        {"disable", EOverviewAction::CLOSE},
        {"select", EOverviewAction::SELECT},
        {"bring", EOverviewAction::BRING},
        {"bring-replace", EOverviewAction::BRING_REPLACE},
        {"replace", EOverviewAction::BRING_REPLACE},
        {"toggle-filter", EOverviewAction::TOGGLE_FILTER},
        {"filter-toggle", EOverviewAction::TOGGLE_FILTER},
        {"toggle-search", EOverviewAction::TOGGLE_FILTER},
        {"search-toggle", EOverviewAction::TOGGLE_FILTER},
    };
    for (const auto& [token, action] : ACTIONS) {
        const auto PARSED = parseOverviewAction(token);
        expect(PARSED && *PARSED == action, "overview action alias failed");
    }
    expect(!parseOverviewAction("nope") && !parseOverviewAction("") &&
               !parseOverviewAction("toggle_filter") && !parseOverviewAction(" TOGGLE "),
           "invalid overview action accepted");

    const std::vector<std::pair<std::string_view, EDefaultAction>> DEFAULTS = {
        {"select", EDefaultAction::SELECT},
        {"focus", EDefaultAction::SELECT},
        {"go", EDefaultAction::SELECT},
        {"bring", EDefaultAction::BRING},
        {"bring-replace", EDefaultAction::BRING_REPLACE},
        {"replace", EDefaultAction::BRING_REPLACE},
    };
    for (const auto& [token, action] : DEFAULTS) {
        const auto PARSED = parseDefaultAction(token);
        expect(PARSED && *PARSED == action, "default action alias failed");
    }
    expect(!parseDefaultAction("nope") && !parseDefaultAction("") && !parseDefaultAction("BRING"),
           "invalid default action accepted");
}

static void testDefaultsAndBasicCommands() {
    auto parsed = parseOverviewCommand("");
    expect(parsed && parsed->action == EOverviewAction::TOGGLE &&
               parsed->options.includeCurrentWorkspace && !parsed->options.startInFilterMode &&
               parsed->options.defaultAction == EDefaultAction::SELECT,
           "empty argument did not produce toggle with default options");

    parsed = parseOverviewCommand(" , \t\n ");
    expect(parsed && parsed->action == EOverviewAction::TOGGLE,
           "separator-only argument did not produce toggle");

    parsed = parseOverviewCommand(" Toggle, other_workspaces default-action=bring ");
    expect(parsed && parsed->action == EOverviewAction::TOGGLE &&
               !parsed->options.includeCurrentWorkspace && !parsed->options.startInFilterMode &&
               parsed->options.defaultAction == EDefaultAction::BRING,
           "dispatcher arguments did not parse");

    parsed = parseOverviewCommand("show filter");
    expect(parsed && parsed->action == EOverviewAction::OPEN && parsed->options.startInFilterMode &&
               parsed->options.includeCurrentWorkspace,
           "show filter did not parse");

    parsed = parseOverviewCommand("search-toggle");
    expect(parsed && parsed->action == EOverviewAction::TOGGLE_FILTER,
           "search-toggle alias failed");

    parsed = parseOverviewCommand("TOGGLE_FILTER");
    expect(parsed && parsed->action == EOverviewAction::TOGGLE_FILTER,
           "underscore action token was not normalized");

    parsed = parseOverviewCommand("default_action=bring_replace");
    expect(parsed && parsed->action == EOverviewAction::TOGGLE &&
               parsed->options.defaultAction == EDefaultAction::BRING_REPLACE,
           "underscore option token was not normalized");

    parsed = parseOverviewCommand("open,filter,\tother-workspaces");
    expect(parsed && parsed->action == EOverviewAction::OPEN && parsed->options.startInFilterMode &&
               !parsed->options.includeCurrentWorkspace,
           "mixed comma/whitespace separators did not parse");

    for (const auto& [token, action] : std::vector<std::pair<std::string_view, EOverviewAction>>{
             {"toggle", EOverviewAction::TOGGLE},
             {"open", EOverviewAction::OPEN},
             {"show", EOverviewAction::OPEN},
             {"on", EOverviewAction::OPEN},
             {"close", EOverviewAction::CLOSE},
             {"off", EOverviewAction::CLOSE},
             {"disable", EOverviewAction::CLOSE},
             {"select", EOverviewAction::SELECT},
             {"bring", EOverviewAction::BRING},
             {"bring-replace", EOverviewAction::BRING_REPLACE},
             {"replace", EOverviewAction::BRING_REPLACE},
             {"toggle-filter", EOverviewAction::TOGGLE_FILTER},
             {"filter-toggle", EOverviewAction::TOGGLE_FILTER},
             {"toggle-search", EOverviewAction::TOGGLE_FILTER},
             {"search-toggle", EOverviewAction::TOGGLE_FILTER},
         }) {
        const auto CMD = parseOverviewCommand(token);
        expect(CMD && CMD->action == action, "command action alias failed");
        expect(CMD && CMD->options.includeCurrentWorkspace && !CMD->options.startInFilterMode &&
                   CMD->options.defaultAction == EDefaultAction::SELECT,
               "command action alias changed default options");
    }
}

static void testCommandOptions() {
    const auto only = parseOverviewCommand("open only_current_workspace filter");
    expect(only && only->options.acceptsWorkspace(true) && !only->options.acceptsWorkspace(false),
           "only-current-workspace must follow the active workspace");
    const auto include = parseOverviewCommand("current-workspace");
    expect(include && include->options.acceptsWorkspace(true) &&
               include->options.acceptsWorkspace(false),
           "current-workspace must still include other workspaces");
    expect(!parseOverviewCommand("other-workspaces only-current-workspace") &&
               !parseOverviewCommand("only-current-workspace exclude-current-workspace"),
           "exclusive workspace flags conflict in either order");
    const std::vector<std::pair<std::string_view, bool>> CURRENT_FLAGS = {
        {"exclude-current-workspace", false},
        {"without-current-workspace", false},
        {"no-current-workspace", false},
        {"other-workspaces", false},
        {"not-current-workspace", false},
        {"include-current-workspace=false", false},
        {"current-workspace=false", false},
        {"all", true},
        {"default", true},
        {"include-current-workspace", true},
        {"with-current-workspace", true},
        {"current-workspace", true},
        {"include-current-workspace=true", true},
        {"current-workspace=true", true},
    };
    for (const auto& [token, expected] : CURRENT_FLAGS) {
        const auto CMD = parseOverviewCommand(token);
        expect(CMD && CMD->options.includeCurrentWorkspace == expected,
               "current-workspace option produced the wrong value");
        // Flip the default first so both directions of each flag are exercised.
        const auto FLIPPED = parseOverviewCommand(
            std::string(expected ? "exclude-current-workspace " : "include-current-workspace ") +
            std::string(token));
        expect(FLIPPED && FLIPPED->options.includeCurrentWorkspace == expected,
               "current-workspace option did not override a previous value");
    }

    for (const auto* token : {"filter", "search", "start-filter", "start-in-filter-mode",
                              "filter-mode", "start-filter=true", "filter-mode=true"}) {
        const auto CMD = parseOverviewCommand(std::string("normal ") + token);
        expect(CMD && CMD->options.startInFilterMode, "filter option did not set filter mode");
        expect(CMD && CMD->options.includeCurrentWorkspace,
               "filter option changed the current-workspace option");
    }

    for (const auto* token :
         {"normal", "navigation", "nav", "start-filter=false", "filter-mode=false"}) {
        const auto CMD = parseOverviewCommand(std::string("filter ") + token);
        expect(CMD && !CMD->options.startInFilterMode,
               "navigation option did not clear filter mode");
    }

    const std::vector<std::pair<std::string_view, EDefaultAction>> DEFAULT_FLAGS = {
        {"default-action=select", EDefaultAction::SELECT},
        {"default-action=focus", EDefaultAction::SELECT},
        {"default-action=go", EDefaultAction::SELECT},
        {"default-action=bring", EDefaultAction::BRING},
        {"default-action=bring-replace", EDefaultAction::BRING_REPLACE},
        {"default-action=replace", EDefaultAction::BRING_REPLACE},
    };
    for (const auto& [token, expected] : DEFAULT_FLAGS) {
        const auto CMD = parseOverviewCommand(token);
        expect(CMD && CMD->options.defaultAction == expected,
               "default-action option produced the wrong action");
    }

    // Later options override earlier ones.
    auto parsed = parseOverviewCommand("filter normal filter exclude-current-workspace all");
    expect(parsed && parsed->options.startInFilterMode && parsed->options.includeCurrentWorkspace,
           "later options did not override earlier ones");

    parsed =
        parseOverviewCommand("filter default-action=bring default-action=bring-replace normal");
    expect(parsed && !parsed->options.startInFilterMode &&
               parsed->options.defaultAction == EDefaultAction::BRING_REPLACE,
           "repeated options were not applied in order");
}

static void testInvalidCommands() {
    auto expectError = [](std::string_view arg, std::string_view message) {
        const auto PARSED = parseOverviewCommand(arg);
        if (PARSED || PARSED.error() != message) {
            std::cerr << "arg: " << arg << "\nexpected error: " << message << '\n';
            if (!PARSED)
                std::cerr << "actual error: " << PARSED.error() << '\n';
            std::exit(1);
        }
    };

    expectError("bring replace", "multiple overview actions provided");
    expectError("open close", "multiple overview actions provided");
    expectError("toggle,off", "multiple overview actions provided");
    expectError("toggle sideways", "unknown overview argument: sideways");
    expectError(" Sideways ", "unknown overview argument: sideways");
    expectError("side_ways", "unknown overview argument: side-ways");
    expectError("default-action=nope", "unknown overview argument: default-action=nope");
    expectError("default-action=", "unknown overview argument: default-action=");
    expectError("default-action", "unknown overview argument: default-action");
    expectError("toggle default_action=nope", "unknown overview argument: default-action=nope");
    expectError("unknown", "unknown overview argument: unknown");
    expectError("filter=1", "unknown overview argument: filter=1");
    expectError("default-action='bring'", "unknown overview argument: default-action='bring'");
}

int main() {
    testNormalization();
    testTokenParsers();
    testDefaultsAndBasicCommands();
    testCommandOptions();
    testInvalidCommands();

    std::cout << "Command behavior tests passed\n";
}
