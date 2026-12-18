#include "overview.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <utility>

#include <hyprland/src/config/ConfigManager.hpp>
#include <hyprland/src/config/ConfigValue.hpp>
#include <hyprland/src/debug/log/Logger.hpp>
#include <hyprland/src/input/InputManager.hpp>
#include <hyprland/src/seat/SeatManager.hpp>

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
    &HyproConfig::PKEYSFILTERCLEAR,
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
    const auto KEYBOARD = keyboardForKeyEvent(event);
    if (!KEYBOARD || !KEYBOARD->m_xkbState) {
        g_consumedKeys.press(event.keycode, EKeyAction::SWALLOW);
        return true;
    }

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

    if (closing) {
        g_consumedKeys.press(event.keycode, EKeyAction::SWALLOW);
        return true;
    }
    g_consumedKeys.press(event.keycode, ACTION);

    switch (ACTION) {
        case EKeyAction::PASS:
        case EKeyAction::SWALLOW:
            if (KEYSYM == XKB_KEY_Home || KEYSYM == XKB_KEY_End || KEYSYM == XKB_KEY_Left ||
                KEYSYM == XKB_KEY_Right)
                editFilter(KEYSYM, "", MODS);
            break;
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
        case EKeyAction::CLOSE_FILTER:
            if (filterMode)
                toggleFilterMode();
            break;
        case EKeyAction::CLEAR_FILTER:
            resetFilterBox();
            setFilterQuery("");
            damage();
            break;
        case EKeyAction::INSERT_TEXT:
            if (!editFilter(KEYSYM, TEXT, MODS))
                setFilterQuery(filterQuery + TEXT);
            break;
        case EKeyAction::WORKSPACE_NUMBER:
            if (const auto number = Hypro::workspaceNumberForKeysym(KEYSYM))
                switchToWorkspaceNumber(*number);
            break;
        case EKeyAction::LEFT:
        case EKeyAction::RIGHT:
        case EKeyAction::UP:
        case EKeyAction::DOWN:
        case EKeyAction::WORKSPACE_LEFT:
        case EKeyAction::WORKSPACE_RIGHT:
        case EKeyAction::DELETE_CHARACTER:
            if (ACTION == EKeyAction::DELETE_CHARACTER)
                deleteKeysym = KEYSYM;
            startKeyRepeat(KEYBOARD, event.keycode, ACTION);
            runRepeatableAction(ACTION, false);
            break;
    }
    return true;
}

void CCombinedOverview::runRepeatableAction(EKeyAction action, bool repeated) {
    switch (action) {
        case EKeyAction::LEFT:
        case EKeyAction::RIGHT:
        case EKeyAction::UP:
        case EKeyAction::DOWN: {
            const bool vertical = action == EKeyAction::UP || action == EKeyAction::DOWN;
            const int  delta    = action == EKeyAction::LEFT || action == EKeyAction::UP ? -1 : 1;
            if (vertical == tapeLayout.vertical &&
                (activeSelection == EActiveSelection::WORKSPACE || previews.empty()))
                moveWorkspaceSelection(delta, false);
            else
                moveSelection(vertical ? 0 : delta, vertical ? delta : 0);
            break;
        }
        case EKeyAction::WORKSPACE_LEFT: moveWorkspaceSelection(-1); break;
        case EKeyAction::WORKSPACE_RIGHT:
            // Holding the shortcut must not create an endless series of workspaces.
            if (repeated && !navigationWrap && !workspaces.empty() &&
                workspaces.back().item.placeholder &&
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
    const auto view = Overview::controller().active();
    if (view && view->isSuspended())
        return;
    bool consumed = false;
    if (event.state == WL_KEYBOARD_KEY_STATE_PRESSED) {
        g_consumedKeys.release(event.keycode);
        consumed = view && view->handleKeyPress(event);
    } else if (event.state == WL_KEYBOARD_KEY_STATE_RELEASED) {
        const auto PRESSED = g_consumedKeys.release(event.keycode);
        if (view && view->repeatingKey == event.keycode)
            view->stopKeyRepeat();
        consumed = PRESSED.has_value();
    } else
        consumed = g_consumedKeys.held(event.keycode);

    if (consumed)
        info.cancelled = true;
}

void handleOverviewButton(const IPointer::SButtonEvent& event, Event::SCallbackInfo& info) {
    if (Overview::controller().active())
        Overview::controller().routePointer(Input::mgr()->getMouseCoordsInternal());
    const auto view = Overview::controller().active();
    if (view && view->isSuspended()) {
        g_consumedButtons.release(event.button);
        return;
    }
    if (event.state != WL_POINTER_BUTTON_STATE_PRESSED) {
        if (view)
            view->pointerRelease(Input::mgr()->getMouseCoordsInternal(), event.button);
        if (g_consumedButtons.release(event.button))
            info.cancelled = true;
        return;
    }

    g_consumedButtons.release(event.button);
    if (!view)
        return;

    info.cancelled = true;
    g_consumedButtons.press(event.button);
    view->pointerPress(Input::mgr()->getMouseCoordsInternal(), event.button);
}

bool handleOverviewAxis(const IPointer::SAxisEvent& event, Event::SCallbackInfo& info) {
    if (!Overview::controller().active())
        return false;
    Overview::controller().routePointer(Input::mgr()->getMouseCoordsInternal());
    const auto view = Overview::controller().active();
    if (!view || view->isSuspended())
        return false;
    // Wheel steps are in v120 units. Preserve continuous touchpad motion
    // on either axis instead of multiplying every pixel by a wheel step.
    const double pixels   = event.deltaDiscrete ? event.deltaDiscrete / 120.0 * 96.0 : event.delta;
    const bool   CONSUMED = view->handleAxis(pixels);
    if (CONSUMED)
        info.cancelled = true;
    return CONSUMED;
}

void resetOverviewInput() {
    g_keyOverrides.reset();
    clearConsumedInput();
}

void clearConsumedInput() {
    g_consumedKeys.clear();
    g_consumedButtons.clear();
}
