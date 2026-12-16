#include "overview.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <utility>

#define private   public
#define protected public
#include <hyprland/src/config/ConfigManager.hpp>
#include <hyprland/src/config/ConfigValue.hpp>
#include <hyprland/src/debug/log/Logger.hpp>
#include <hyprland/src/input/InputManager.hpp>
#include <hyprland/src/seat/SeatManager.hpp>
#undef private
#undef protected

#include <hyprland/src/helpers/Color.hpp>
#include <xkbcommon/xkbcommon.h>

#include "config_helpers.hpp"
#include "core/keys.hpp"
#include "settings.hpp"

using Hypro::EKeyAction;
using Hypro::EKeySet;
using Hypro::SKeyChord;

static_assert(Hypro::MOD_SHIFT == static_cast<uint32_t>(Input::HL_MODIFIER_SHIFT) &&
              Hypro::MOD_CTRL == static_cast<uint32_t>(Input::HL_MODIFIER_CTRL) &&
              Hypro::MOD_ALT == static_cast<uint32_t>(Input::HL_MODIFIER_ALT) &&
              Hypro::MOD_SUPER == static_cast<uint32_t>(Input::HL_MODIFIER_META));

using KeySetting = const CConfigValue<Config::STRING>& (*)();

static constexpr Hypro::KeySetArray<KeySetting> KEY_SET_SETTINGS = {
    &HyproConfig::PKEYSLEFT,
    &HyproConfig::PKEYSRIGHT,
    &HyproConfig::PKEYSUP,
    &HyproConfig::PKEYSDOWN,
    &HyproConfig::PKEYSDEFAULTACTION,
    &HyproConfig::PKEYSBRING,
    &HyproConfig::PKEYSBRINGREPLACE,
    &HyproConfig::PKEYSCLOSE,
    &HyproConfig::PKEYSFILTERTOGGLE,
    &HyproConfig::PKEYSFILTERCLOSE,
    &HyproConfig::PKEYSFILTERBRING,
    &HyproConfig::PKEYSFILTERBRINGREPLACE,
    &HyproConfig::PKEYSFILTERLEFT,
    &HyproConfig::PKEYSFILTERRIGHT,
    &HyproConfig::PKEYSFILTERUP,
    &HyproConfig::PKEYSFILTERDOWN,
    &HyproConfig::PKEYSTAPELEFT,
    &HyproConfig::PKEYSTAPERIGHT,
    &HyproConfig::PKEYSTOGGLEFOCUS,
};

static Hypro::CKeyOverrideState g_keyOverrides;
static Hypro::CConsumedKeys     g_consumedKeys;
static Hypro::CConsumedButtons  g_consumedButtons;

Hypro::CKeyOverrideState&       Hypro::keyOverrides() {
    return g_keyOverrides;
}

static Hypro::SKeyBindings activeKeyBindings() {
    const auto&                     OVERRIDES = g_keyOverrides.active();
    Hypro::KeySetArray<std::string> configured;
    for (size_t i = 0; i < Hypro::KEY_SET_COUNT; ++i) {
        if (!OVERRIDES[i])
            configured[i] = *KEY_SET_SETTINGS[i]();
    }

    auto bindings = Hypro::compileKeyBindings(
        Hypro::resolveKeySpecs(OVERRIDES, configured, *HyproConfig::PKEYSGO()));
    for (const auto& invalid : bindings.invalid)
        LOG(Log::WARN, "[hyproverview] ignoring invalid key binding {}", invalid);
    return bindings;
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
static std::string printableTextForKey(xkb_state* state, xkb_keycode_t keycode, uint32_t mods) {
    constexpr uint32_t TEXT_BLOCKING_MODS = Hypro::MOD_CTRL | Hypro::MOD_ALT | Hypro::MOD_SUPER;
    if (!state || (mods & TEXT_BLOCKING_MODS) != 0)
        return "";

    char      buffer[64] = {};
    const int len        = xkb_state_key_get_utf8(state, keycode, buffer, sizeof(buffer));
    if (len <= 0)
        return "";

    std::string result(buffer, std::min<int>(len, sizeof(buffer) - 1));
    if (std::ranges::any_of(result, [](unsigned char c) { return std::iscntrl(c); }))
        return "";

    return result;
}

static SP<IKeyboard> keyboardForKeyEvent(const IKeyboard::SKeyEvent& event) {
    if (event.state == WL_KEYBOARD_KEY_STATE_PRESSED) {
        for (const auto& keyboard : Input::mgr()->m_keyboards) {
            if (keyboard && keyboard->m_enabled && keyboard->getPressed(event.keycode))
                return keyboard;
        }
    }

    return Seat::mgr() && !Seat::mgr()->m_keyboard.expired() ? Seat::mgr()->m_keyboard.lock() :
                                                               nullptr;
}

bool CCombinedOverview::handleKeyPress(const IKeyboard::SKeyEvent& event) {
    stopKeyRepeat();
    if (closing)
        return false;

    const auto KEYBOARD = keyboardForKeyEvent(event);
    if (!KEYBOARD || !KEYBOARD->m_xkbState)
        return false;

    if (!keyBindings || keyBindingsGeneration != g_keyOverrides.generation()) {
        keyBindings           = activeKeyBindings();
        keyBindingsGeneration = g_keyOverrides.generation();
    }

    const auto KEYCODE = event.keycode + 8;
    const auto KEYSYM  = xkb_state_key_get_one_sym(KEYBOARD->m_xkbState, KEYCODE);
    const auto MODS    = static_cast<uint32_t>(Input::mgr()->getModsFromAllKBs());
    const auto TEXT =
        filterMode ? printableTextForKey(KEYBOARD->m_xkbState, KEYCODE, MODS) : std::string();
    const auto ACTION = Hypro::classifyKey(*keyBindings, filterMode,
                                           {.keysym = KEYSYM, .mods = MODS}, !TEXT.empty());
    if (ACTION == EKeyAction::PASS)
        return false;

    g_consumedKeys.press(event.keycode, ACTION);

    switch (ACTION) {
        case EKeyAction::PASS:
        case EKeyAction::SWALLOW: break;
        case EKeyAction::TOGGLE_FOCUS:
            if (activeSelection == EActiveSelection::WORKSPACE && !previews.empty())
                moveSelection(0, 0);
            else if (!workspaces.empty())
                selectWorkspace(std::max(0, selectedWorkspaceIndex), false);
            break;
        case EKeyAction::DEFAULT_ACTION: runDefaultSelected(); break;
        case EKeyAction::BRING: activateSelection(true, false); break;
        case EKeyAction::BRING_REPLACE: activateSelection(true, true); break;
        case EKeyAction::CLOSE: close(false); break;
        case EKeyAction::TOGGLE_FILTER: toggleFilterMode(); break;
        case EKeyAction::CLEAR_FILTER: setFilterQuery(""); break;
        case EKeyAction::INSERT_TEXT: setFilterQuery(filterQuery + TEXT); break;
        case EKeyAction::LEFT:
        case EKeyAction::RIGHT:
        case EKeyAction::UP:
        case EKeyAction::DOWN:
        case EKeyAction::WORKSPACE_LEFT:
        case EKeyAction::WORKSPACE_RIGHT:
        case EKeyAction::DELETE_CHARACTER:
            startKeyRepeat(KEYBOARD, event.keycode, ACTION);
            runRepeatableAction(ACTION, false);
            break;
    }
    return true;
}

void CCombinedOverview::runRepeatableAction(EKeyAction action, bool repeated) {
    switch (action) {
        case EKeyAction::LEFT:
        case EKeyAction::RIGHT: {
            const int delta = action == EKeyAction::LEFT ? -1 : 1;
            if (activeSelection == EActiveSelection::WORKSPACE || previews.empty())
                selectWorkspace(Hypro::moveWorkspaceTapeSelection(selectedWorkspaceIndex,
                                                                  (int)workspaces.size(), delta),
                                false);
            else
                moveSelection(delta, 0);
            break;
        }
        case EKeyAction::UP: moveSelection(0, -1); break;
        case EKeyAction::DOWN: moveSelection(0, 1); break;
        case EKeyAction::WORKSPACE_LEFT: moveWorkspaceSelection(-1); break;
        case EKeyAction::WORKSPACE_RIGHT:
            // Holding the shortcut must not create an endless series of workspaces.
            if (repeated && !workspaces.empty() && workspaces.back().item.placeholder &&
                selectedWorkspaceIndex + 1 >= (int)workspaces.size() - 1)
                stopKeyRepeat();
            else
                moveWorkspaceSelection(1);
            break;
        case EKeyAction::DELETE_CHARACTER:
            if (!deleteFilterCharacter())
                stopKeyRepeat();
            break;
        default: break;
    }
}

void handleOverviewKey(const IKeyboard::SKeyEvent& event, Event::SCallbackInfo& info) {
    if (g_pOverview && g_pOverview->isSuspended())
        return;
    bool consumed = false;
    if (event.state == WL_KEYBOARD_KEY_STATE_PRESSED) {
        g_consumedKeys.release(event.keycode);
        consumed = g_pOverview && g_pOverview->handleKeyPress(event);
    } else if (event.state == WL_KEYBOARD_KEY_STATE_RELEASED) {
        const auto PRESSED = g_consumedKeys.release(event.keycode);
        if (g_pOverview && g_pOverview->repeatingKey == event.keycode)
            g_pOverview->stopKeyRepeat();
        consumed = PRESSED.has_value();
    } else
        consumed = g_consumedKeys.held(event.keycode);

    if (consumed)
        info.cancelled = true;
}

void handleOverviewButton(const IPointer::SButtonEvent& event, Event::SCallbackInfo& info) {
    if (g_pOverview && g_pOverview->isSuspended()) {
        g_consumedButtons.release(event.button);
        return;
    }
    if (event.state != WL_POINTER_BUTTON_STATE_PRESSED) {
        if (g_pOverview)
            g_pOverview->pointerRelease(Input::mgr()->getMouseCoordsInternal(), event.button);
        if (g_consumedButtons.release(event.button))
            info.cancelled = true;
        return;
    }

    g_consumedButtons.release(event.button);
    if (!g_pOverview)
        return;

    info.cancelled = true;
    g_consumedButtons.press(event.button);
    g_pOverview->pointerPress(Input::mgr()->getMouseCoordsInternal(), event.button);
}

bool handleOverviewAxis(const IPointer::SAxisEvent& event, Event::SCallbackInfo& info) {
    if (!g_pOverview || g_pOverview->isSuspended())
        return false;
    // Wheel steps are in v120 units. Preserve continuous touchpad motion
    // on either axis instead of multiplying every pixel by a wheel step.
    const double pixels   = event.deltaDiscrete ? event.deltaDiscrete / 120.0 * 96.0 : event.delta;
    const bool   CONSUMED = g_pOverview->handleAxis(pixels);
    if (CONSUMED)
        info.cancelled = true;
    return CONSUMED;
}

void resetOverviewInput() {
    g_keyOverrides.reset();
    g_consumedKeys.clear();
    g_consumedButtons.clear();
}
