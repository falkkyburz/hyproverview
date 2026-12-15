#pragma once

#define WLR_USE_UNSTABLE

#include <hyprland/src/SharedDefs.hpp>

#include <string>

#include "core/command.hpp"

SDispatchResult onHyproDispatcher(const std::string& arg);
SDispatchResult runHyproCommand(const Hypro::SOverviewCommand& command);
