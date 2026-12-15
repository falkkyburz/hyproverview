#include "dispatcher.hpp"

#include <hyprland/src/desktop/state/FocusState.hpp>

#include <memory>

#include "render/render.hpp"
#include "ui/overview.hpp"

namespace {
    CCombinedOverview* interactiveOverview() {
        return g_pOverview && !g_pOverview->isClosing() ? g_pOverview.get() : nullptr;
    }

    SDispatchResult openOverview(const Hypro::SWindowOverviewOptions& options) {
        const auto MONITOR = Desktop::focusState()->monitor();
        if (!MONITOR)
            return {.success = false, .error = "no focused monitor"};

        closeOverviewImmediately();
        g_pOverview = std::make_unique<CCombinedOverview>(MONITOR, options);
        setOverviewMonitor(MONITOR);
        return {};
    }

    void closeWithSelection(bool bring, bool replaceInitial) {
        if (auto* overview = interactiveOverview()) {
            overview->selectHoveredWindow();
            overview->close(true, bring, replaceInitial);
        }
    }
}

SDispatchResult runHyproCommand(const Hypro::SOverviewCommand& command) {
    using Hypro::EOverviewAction;

    switch (command.action) {
        case EOverviewAction::SELECT: closeWithSelection(false, false); return {};
        case EOverviewAction::BRING: closeWithSelection(true, false); return {};
        case EOverviewAction::BRING_REPLACE: closeWithSelection(true, true); return {};
        case EOverviewAction::CLOSE:
            if (auto* overview = interactiveOverview())
                overview->close(false);
            return {};
        case EOverviewAction::TOGGLE:
            if (auto* overview = interactiveOverview()) {
                overview->close(false);
                return {};
            }
            return openOverview(command.options);
        case EOverviewAction::TOGGLE_FILTER:
            if (auto* overview = interactiveOverview()) {
                overview->toggleFilterMode();
                return {};
            }
            {
                auto options              = command.options;
                options.startInFilterMode = true;
                return openOverview(options);
            }
        case EOverviewAction::OPEN: return openOverview(command.options);
    }

    return {.success = false, .error = "unhandled overview action"};
}

SDispatchResult onHyproDispatcher(const std::string& arg) {
    const auto COMMAND = Hypro::parseOverviewCommand(arg);
    if (!COMMAND)
        return {.success = false, .error = COMMAND.error()};
    return runHyproCommand(*COMMAND);
}
