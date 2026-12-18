#include "core/keys.hpp"

#include <cstdlib>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using Hypro::CConsumedButtons;
using Hypro::CConsumedKeys;
using Hypro::CKeyOverrideState;
using Hypro::EKeyAction;
using Hypro::EKeySet;
using Hypro::KeyOverrides;
using Hypro::KeySetArray;
using Hypro::KeySpecs;
using Hypro::SKeyBindings;
using Hypro::SKeyChord;

static void expect(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

static KeySetArray<std::string> configuredKeys() {
    return {
        "a,h,left",
        "d,l,right",
        "w,k,up",
        "s,j,down",
        "",
        "b,shift+return,shift+space",
        "shift+b",
        "escape,q",
        "/",
        "escape",
        "",
        "",
        "left,super+a",
        "right,super+d",
        "up,super+w",
        "down,super+s",
        "",
        "",
        "tab,shift+tab",
        "",
    };
}

static SKeyBindings defaultBindings() {
    return Hypro::compileKeyBindings(
        Hypro::resolveKeySpecs({}, configuredKeys(), "return,enter,space,g,f"));
}

static void testKeyChords() {
    const auto CHORD = Hypro::parseKeyChord(" Ctrl + Shift + B ");
    expect(CHORD && CHORD->keysym == XKB_KEY_b &&
               CHORD->mods == (Hypro::MOD_CTRL | Hypro::MOD_SHIFT),
           "modified chord did not parse");

    const auto ALIAS_CHORD = Hypro::parseKeyChord("SUPER + Return");
    expect(ALIAS_CHORD && ALIAS_CHORD->keysym == XKB_KEY_Return &&
               ALIAS_CHORD->mods == Hypro::MOD_SUPER,
           "super alias or case-insensitive key alias failed");

    for (const auto& [alias, sym] : std::vector<std::pair<std::string_view, xkb_keysym_t>>{
             {"enter", XKB_KEY_Return},
             {"space", XKB_KEY_space},
             {"escape", XKB_KEY_Escape},
             {"esc", XKB_KEY_Escape},
             {"bs", XKB_KEY_BackSpace},
             {"del", XKB_KEY_Delete},
             {"slash", XKB_KEY_slash},
             {"/", XKB_KEY_slash},
             {"left", XKB_KEY_Left},
             {"arrowleft", XKB_KEY_Left},
             {"right", XKB_KEY_Right},
             {"arrowright", XKB_KEY_Right},
             {"up", XKB_KEY_Up},
             {"arrowup", XKB_KEY_Up},
             {"down", XKB_KEY_Down},
             {"arrowdown", XKB_KEY_Down},
         }) {
        const auto PARSED = Hypro::parseKeyChord(alias);
        expect(PARSED && PARSED->keysym == sym && PARSED->mods == 0,
               "key alias did not parse correctly");
    }

    expect(Hypro::parseKeyChord("mod+control+alt+meta+shift+a")->mods ==
               (Hypro::MOD_SHIFT | Hypro::MOD_CTRL | Hypro::MOD_ALT | Hypro::MOD_SUPER),
           "modifier aliases did not accumulate");

    for (const auto* invalid :
         {"", "ctrl", "ctrl++b", "a+b", "a+ctrl+b", "left+right", "nosuchkey", "ctrl+", "+a", " "})
        expect(!Hypro::parseKeyChord(invalid), "invalid chord accepted");

    KeySpecs specs;
    specs[static_cast<std::size_t>(EKeySet::LEFT)]      = {"a", "bogus"};
    specs[static_cast<std::size_t>(EKeySet::TAPE_LEFT)] = {"comma", "also-bogus"};
    const auto BINDINGS                                 = Hypro::compileKeyBindings(specs);
    expect(BINDINGS.chords[static_cast<std::size_t>(EKeySet::LEFT)].size() == 1 &&
               BINDINGS.chords[static_cast<std::size_t>(EKeySet::TAPE_LEFT)].size() == 1 &&
               BINDINGS.invalid.size() == 2 && BINDINGS.invalid[0] == "left: bogus" &&
               BINDINGS.invalid[1] == "tape_left: also-bogus",
           "invalid binding was not reported");
}

static void testKeySetMetadata() {
    static_assert(Hypro::KEY_SET_COUNT == 20, "expected 20 key sets");
    static_assert(static_cast<std::size_t>(EKeySet::TAPE_LEFT) == 16);
    static_assert(static_cast<std::size_t>(EKeySet::TAPE_RIGHT) == 17);
    static_assert(static_cast<std::size_t>(EKeySet::FILTER_CLEAR) == 19);

    for (std::size_t i = 0; i < Hypro::KEY_SET_COUNT; ++i) {
        expect(Hypro::keySetName(static_cast<EKeySet>(i)) == Hypro::KEY_SET_NAMES[i],
               "keySetName disagrees with KEY_SET_NAMES");
    }

    expect(Hypro::keySetName(EKeySet::LEFT) == "left", "left key set name changed");
    expect(Hypro::keySetName(EKeySet::DEFAULT_ACTION) == "default_action",
           "default_action key set name changed");
    expect(Hypro::keySetName(EKeySet::FILTER_DOWN) == "filter_down",
           "filter_down key set name changed");
    expect(Hypro::keySetName(EKeySet::TAPE_LEFT) == "tape_left", "tape_left key set name mismatch");
    expect(Hypro::keySetName(EKeySet::TAPE_RIGHT) == "tape_right",
           "tape_right key set name mismatch");
}

static void testSplitAndResolveSpecs() {
    expect(Hypro::splitKeyList(" A , Shift+H ,, ").size() == 2 &&
               Hypro::splitKeyList(" A , Shift+H ,, ")[0] == "a" &&
               Hypro::splitKeyList(" A , Shift+H ,, ")[1] == "shift+h",
           "splitKeyList did not trim, lowercase, or drop empty entries");
    expect(Hypro::splitKeyList("").empty() && Hypro::splitKeyList(" , ").empty(),
           "empty key list did not produce an empty result");

    auto configured                                               = KeySetArray<std::string>{};
    configured[static_cast<std::size_t>(EKeySet::CLOSE)]          = "x";
    configured[static_cast<std::size_t>(EKeySet::DEFAULT_ACTION)] = "";
    configured[static_cast<std::size_t>(EKeySet::TAPE_RIGHT)]     = "period";

    KeyOverrides overrides;
    overrides[static_cast<std::size_t>(EKeySet::LEFT)]      = std::vector<std::string>{"y"};
    overrides[static_cast<std::size_t>(EKeySet::TAPE_LEFT)] = std::vector<std::string>{"comma"};

    const auto SPECS = Hypro::resolveKeySpecs(overrides, configured, "g");
    expect(SPECS[static_cast<std::size_t>(EKeySet::LEFT)] == std::vector<std::string>{"y"},
           "override was not applied");
    expect(SPECS[static_cast<std::size_t>(EKeySet::TAPE_LEFT)] == std::vector<std::string>{"comma"},
           "tape_left override was not applied");
    expect(SPECS[static_cast<std::size_t>(EKeySet::CLOSE)] == std::vector<std::string>{"x"},
           "partial override dropped the configured keys_close");
    expect(SPECS[static_cast<std::size_t>(EKeySet::DEFAULT_ACTION)] ==
               std::vector<std::string>{"g"},
           "keys_go fallback was not used");
    expect(SPECS[static_cast<std::size_t>(EKeySet::TAPE_RIGHT)] ==
               std::vector<std::string>{"period"},
           "configured tape_right key was not resolved");

    KeyOverrides explicitEmptyDefault;
    explicitEmptyDefault[static_cast<std::size_t>(EKeySet::DEFAULT_ACTION)] =
        std::vector<std::string>{};
    const auto EMPTY_DEFAULT_SPECS = Hypro::resolveKeySpecs(explicitEmptyDefault, configured, "g");
    expect(EMPTY_DEFAULT_SPECS[static_cast<std::size_t>(EKeySet::DEFAULT_ACTION)].empty(),
           "explicit empty default_action override fell back to keys_go");

    auto explicitDefault                                               = configured;
    explicitDefault[static_cast<std::size_t>(EKeySet::DEFAULT_ACTION)] = "enter";
    expect(Hypro::resolveKeySpecs({}, explicitDefault,
                                  "g")[static_cast<std::size_t>(EKeySet::DEFAULT_ACTION)] ==
               std::vector<std::string>{"enter"},
           "configured default_action did not override keys_go fallback");
}

static void testNavigationKeys() {
    const auto KEYS = defaultBindings();
    auto       nav  = [&](xkb_keysym_t sym, std::uint32_t mods) {
        return Hypro::classifyKey(KEYS, false, {.keysym = sym, .mods = mods}, false);
    };

    expect(nav(XKB_KEY_h, 0) == EKeyAction::LEFT, "h did not move left");
    expect(nav(XKB_KEY_Return, 0) == EKeyAction::DEFAULT_ACTION,
           "legacy keys_go fallback was not used");
    expect(nav(XKB_KEY_B, Hypro::MOD_SHIFT) == EKeyAction::BRING_REPLACE,
           "shift+b did not bring-replace");
    expect(nav(XKB_KEY_b, 0) == EKeyAction::BRING, "b did not bring");
    expect(nav(XKB_KEY_Return, Hypro::MOD_SHIFT) == EKeyAction::BRING,
           "shift+return did not bring");
    expect(nav(XKB_KEY_Escape, 0) == EKeyAction::CLOSE, "escape did not close");
    expect(nav(XKB_KEY_slash, 0) == EKeyAction::TOGGLE_FILTER, "slash did not toggle filter");
    expect(Hypro::workspaceNumberForKeysym(XKB_KEY_1) == 1 &&
               Hypro::workspaceNumberForKeysym(XKB_KEY_9) == 9 &&
               Hypro::workspaceNumberForKeysym(XKB_KEY_KP_5) == 5 &&
               !Hypro::workspaceNumberForKeysym(XKB_KEY_0),
           "workspace number mapping failed");
    expect(nav(XKB_KEY_1, 0) == EKeyAction::WORKSPACE_NUMBER &&
               nav(XKB_KEY_9, 0) == EKeyAction::WORKSPACE_NUMBER &&
               nav(XKB_KEY_KP_5, 0) == EKeyAction::WORKSPACE_NUMBER,
           "number key did not request a workspace switch");
    expect(nav(XKB_KEY_1, Hypro::MOD_SHIFT) == EKeyAction::WORKSPACE_NUMBER &&
               nav(XKB_KEY_1, Hypro::MOD_CTRL) == EKeyAction::SWALLOW &&
               nav(XKB_KEY_1, Hypro::MOD_ALT) == EKeyAction::PASS &&
               nav(XKB_KEY_0, 0) == EKeyAction::SWALLOW,
           "number modifiers or out-of-range digits misbehaved");
    expect(nav(XKB_KEY_h, Hypro::MOD_CTRL) == EKeyAction::SWALLOW &&
               nav(XKB_KEY_l, Hypro::MOD_CTRL) == EKeyAction::SWALLOW,
           "removed tape Ctrl defaults still fired or leaked");
    auto tape                                           = configuredKeys();
    tape[static_cast<std::size_t>(EKeySet::TAPE_LEFT)]  = "comma";
    tape[static_cast<std::size_t>(EKeySet::TAPE_RIGHT)] = "period";
    const auto TAPE_BINDINGS = Hypro::compileKeyBindings(Hypro::resolveKeySpecs({}, tape, ""));
    expect(Hypro::classifyKey(TAPE_BINDINGS, false, {XKB_KEY_comma, 0}, false) ==
                   EKeyAction::WORKSPACE_LEFT &&
               Hypro::classifyKey(TAPE_BINDINGS, false, {XKB_KEY_period, 0}, false) ==
                   EKeyAction::WORKSPACE_RIGHT,
           "custom tape keys did not select workspaces");
    expect(Hypro::classifyKey(TAPE_BINDINGS, false, {XKB_KEY_comma, Hypro::MOD_SHIFT}, false) ==
               EKeyAction::SWALLOW,
           "shift+comma must neither navigate nor reach a client");
    expect(nav(XKB_KEY_x, 0) == EKeyAction::SWALLOW &&
               nav(XKB_KEY_X, Hypro::MOD_SHIFT) == EKeyAction::SWALLOW &&
               nav(XKB_KEY_BackSpace, 0) == EKeyAction::SWALLOW,
           "unbound typing escaped navigation mode");
    expect(nav(XKB_KEY_Shift_L, 0) == EKeyAction::PASS &&
               nav(XKB_KEY_x, Hypro::MOD_ALT) == EKeyAction::PASS,
           "modifier or global shortcut blocked in navigation mode");
    expect(nav(XKB_KEY_h, Hypro::MOD_SUPER) == EKeyAction::PASS,
           "super+h was captured by a plain binding");
    expect(nav(XKB_KEY_Tab, 0) == EKeyAction::TOGGLE_FOCUS, "tab did not toggle focus");
    expect(nav(XKB_KEY_ISO_Left_Tab, Hypro::MOD_SHIFT) == EKeyAction::TOGGLE_FOCUS,
           "shift+tab did not toggle focus");
    expect(nav(XKB_KEY_Tab, Hypro::MOD_SUPER) == EKeyAction::PASS, "super+tab was captured");
    auto custom                                             = configuredKeys();
    custom[static_cast<std::size_t>(EKeySet::TOGGLE_FOCUS)] = "ctrl+t";
    const auto remapped = Hypro::compileKeyBindings(Hypro::resolveKeySpecs({}, custom, ""));
    expect(Hypro::classifyKey(remapped, false, {XKB_KEY_Tab, 0}, false) == EKeyAction::SWALLOW,
           "remapped Tab must not reach the client");
    expect(Hypro::classifyKey(remapped, true, {XKB_KEY_t, Hypro::MOD_CTRL}, false) ==
               EKeyAction::TOGGLE_FOCUS,
           "custom focus chord failed in filter mode");
    expect(nav(XKB_KEY_c, Hypro::MOD_CTRL) == EKeyAction::SWALLOW, "Ctrl+C escaped to the client");

    // Filter-navigation sets do not apply in normal navigation mode.
    expect(nav(XKB_KEY_Left, 0) == EKeyAction::LEFT,
           "normal navigation binding did not fire in navigation mode");
    expect(nav(XKB_KEY_p, Hypro::MOD_CTRL) == EKeyAction::SWALLOW,
           "filter navigation binding fired in navigation mode");
    expect(nav(XKB_KEY_w, Hypro::MOD_SUPER) == EKeyAction::PASS,
           "filter navigation binding fired in navigation mode");
}

static void testBindingsModifierMasking() {
    KeySpecs specs;
    specs[static_cast<std::size_t>(EKeySet::LEFT)]  = {"shift+a"};
    specs[static_cast<std::size_t>(EKeySet::RIGHT)] = {"ctrl+B"};
    const auto KEYS                                 = Hypro::compileKeyBindings(specs);
    expect(KEYS.matches(EKeySet::LEFT, {.keysym = XKB_KEY_A, .mods = Hypro::MOD_SHIFT | (1U << 1)}),
           "unhandled modifier bits prevented a match");
    expect(!KEYS.matches(EKeySet::LEFT, {.keysym = XKB_KEY_A, .mods = 0}),
           "shift binding matched without shift");
    expect(KEYS.matches(EKeySet::RIGHT, {.keysym = XKB_KEY_B, .mods = Hypro::MOD_CTRL}),
           "uppercase pressed keysym did not match a lowercase binding");
}

static void testFilterKeys() {
    const auto KEYS   = defaultBindings();
    auto       filter = [&](xkb_keysym_t sym, std::uint32_t mods, bool text) {
        return Hypro::classifyKey(KEYS, true, {.keysym = sym, .mods = mods}, text);
    };

    expect(filter(XKB_KEY_a, 0, true) == EKeyAction::INSERT_TEXT, "printable key not typed");
    expect(filter(XKB_KEY_3, 0, true) == EKeyAction::INSERT_TEXT,
           "number key switched workspaces in filter mode");
    expect(filter(XKB_KEY_q, 0, true) == EKeyAction::INSERT_TEXT,
           "navigation close key fired in filter mode");
    expect(filter(XKB_KEY_space, 0, true) == EKeyAction::INSERT_TEXT,
           "space ran the default action in filter mode");
    expect(filter(XKB_KEY_Return, 0, false) == EKeyAction::DEFAULT_ACTION,
           "return did not run the default action");
    expect(filter(XKB_KEY_KP_Enter, 0, false) == EKeyAction::SWALLOW,
           "unbound keypad enter was not swallowed in filter mode");

    Hypro::KeySpecs kpSpecs;
    kpSpecs[static_cast<std::size_t>(EKeySet::DEFAULT_ACTION)] = {"kp_enter"};
    const auto KP_BINDINGS                                     = Hypro::compileKeyBindings(kpSpecs);
    expect(Hypro::classifyKey(KP_BINDINGS, true, {.keysym = XKB_KEY_KP_Enter, .mods = 0}, false) ==
               EKeyAction::DEFAULT_ACTION,
           "bound keypad enter did not run the default action in filter mode");
    expect(filter(XKB_KEY_b, Hypro::MOD_CTRL, false) == EKeyAction::SWALLOW &&
               filter(XKB_KEY_B, Hypro::MOD_CTRL | Hypro::MOD_SHIFT, false) ==
                   EKeyAction::SWALLOW &&
               filter(XKB_KEY_g, Hypro::MOD_CTRL, false) == EKeyAction::SWALLOW &&
               filter(XKB_KEY_a, Hypro::MOD_CTRL, false) == EKeyAction::SWALLOW &&
               filter(XKB_KEY_d, Hypro::MOD_CTRL, false) == EKeyAction::SWALLOW &&
               filter(XKB_KEY_p, Hypro::MOD_CTRL, false) == EKeyAction::SWALLOW &&
               filter(XKB_KEY_n, Hypro::MOD_CTRL, false) == EKeyAction::SWALLOW &&
               filter(XKB_KEY_u, Hypro::MOD_CTRL, false) == EKeyAction::SWALLOW,
           "removed Ctrl defaults still fired or leaked");
    expect(filter(XKB_KEY_Escape, 0, false) == EKeyAction::CLOSE_FILTER,
           "escape did not exit filter mode");
    expect(filter(XKB_KEY_slash, 0, false) == EKeyAction::TOGGLE_FILTER,
           "filter toggle binding did not fire");
    expect(filter(XKB_KEY_a, Hypro::MOD_SUPER, false) == EKeyAction::LEFT,
           "super+a filter binding lost");
    expect(filter(XKB_KEY_Left, 0, false) == EKeyAction::LEFT, "filter left binding did not fire");
    expect(filter(XKB_KEY_BackSpace, 0, false) == EKeyAction::DELETE_CHARACTER,
           "backspace did not delete");
    expect(filter(XKB_KEY_Delete, 0, false) == EKeyAction::DELETE_CHARACTER,
           "delete did not delete");
    auto customFilter                                             = configuredKeys();
    customFilter[static_cast<std::size_t>(EKeySet::FILTER_CLEAR)] = "ctrl+u";
    customFilter[static_cast<std::size_t>(EKeySet::FILTER_BRING)] = "ctrl+b";
    const auto CUSTOM_FILTER =
        Hypro::compileKeyBindings(Hypro::resolveKeySpecs({}, customFilter, ""));
    expect(Hypro::classifyKey(CUSTOM_FILTER, true, {XKB_KEY_u, Hypro::MOD_CTRL}, false) ==
                   EKeyAction::CLEAR_FILTER &&
               Hypro::classifyKey(CUSTOM_FILTER, true, {XKB_KEY_b, Hypro::MOD_CTRL}, false) ==
                   EKeyAction::BRING,
           "custom Ctrl filter bindings were not re-enabled");
    expect(filter(XKB_KEY_u, Hypro::MOD_CTRL | Hypro::MOD_SUPER, false) == EKeyAction::PASS,
           "ctrl+super+u was swallowed in filter mode");
    expect(filter(XKB_KEY_u, Hypro::MOD_CTRL | Hypro::MOD_ALT, false) == EKeyAction::PASS,
           "ctrl+alt+u was swallowed in filter mode");

    // Tape navigation is navigation-only and must not fire in filter mode.
    expect(filter(XKB_KEY_comma, 0, true) == EKeyAction::INSERT_TEXT,
           "tape_left intercepted text input in filter mode");
    expect(filter(XKB_KEY_comma, 0, false) == EKeyAction::SWALLOW,
           "tape_left fired or leaked in filter mode");
    expect(filter(XKB_KEY_period, Hypro::MOD_CTRL, false) == EKeyAction::SWALLOW,
           "tape_right fired or leaked in filter mode");

    expect(filter(XKB_KEY_Tab, Hypro::MOD_SUPER, false) == EKeyAction::PASS,
           "super+tab was swallowed in filter mode");
    expect(filter(XKB_KEY_Escape, Hypro::MOD_SUPER, false) == EKeyAction::PASS,
           "super+escape was swallowed in filter mode");
    expect(filter(XKB_KEY_x, Hypro::MOD_ALT, false) == EKeyAction::PASS,
           "alt+x was swallowed in filter mode");
    expect(filter(XKB_KEY_BackSpace, Hypro::MOD_SUPER, false) == EKeyAction::PASS,
           "super+backspace was swallowed in filter mode");
    expect(filter(XKB_KEY_Super_L, Hypro::MOD_SUPER, false) == EKeyAction::PASS,
           "modifier press was swallowed in filter mode");
    expect(filter(XKB_KEY_Control_L, Hypro::MOD_CTRL, false) == EKeyAction::PASS,
           "ctrl press was swallowed in filter mode");
    expect(filter(XKB_KEY_Shift_L, 0, false) == EKeyAction::PASS,
           "shift press was swallowed in filter mode");

    expect(filter(XKB_KEY_c, Hypro::MOD_CTRL, false) == EKeyAction::SWALLOW,
           "ctrl+c leaked to the client in filter mode");
    expect(filter(XKB_KEY_q, Hypro::MOD_CTRL, false) == EKeyAction::SWALLOW,
           "ctrl+q leaked to the client in filter mode");
    expect(filter(XKB_KEY_Tab, 0, false) == EKeyAction::TOGGLE_FOCUS,
           "tab did not toggle focus in filter mode");
    expect(filter(XKB_KEY_F5, 0, false) == EKeyAction::SWALLOW,
           "f5 leaked to the client in filter mode");
}

static void testConsumedKeys() {
    CConsumedKeys keys;
    expect(!keys.release(30), "release of an unconsumed press was consumed");
    expect(!keys.held(30), "unconsumed key reported as held");

    keys.press(14, EKeyAction::DELETE_CHARACTER);
    expect(keys.held(14), "consumed press not held");
    expect(keys.release(14) == EKeyAction::DELETE_CHARACTER, "release lost its action");
    expect(!keys.release(14), "release consumed twice");
    expect(!keys.held(14), "released key still held");

    // Pressing the same key again replaces its tracked action.
    keys.press(14, EKeyAction::DELETE_CHARACTER);
    keys.press(14, EKeyAction::INSERT_TEXT);
    expect(keys.held(14), "re-pressed key not held");
    expect(keys.release(14) == EKeyAction::INSERT_TEXT, "re-press did not replace the action");
    expect(!keys.release(14), "key remained held after replacement release");

    keys.press(15, EKeyAction::LEFT);
    keys.press(16, EKeyAction::CLOSE);
    expect(keys.release(16) == EKeyAction::CLOSE, "second key release failed");
    expect(keys.held(15) && !keys.held(16), "independently tracked keys interfered");
    keys.clear();
    expect(!keys.held(15) && !keys.release(15), "clear did not drop held keys");
}

static void testConsumedButtons() {
    CConsumedButtons buttons;
    expect(!buttons.release(272), "release of an unconsumed button was consumed");

    buttons.press(272);
    buttons.press(272);
    expect(buttons.release(272), "consumed button release was not consumed");
    expect(!buttons.release(272), "button release consumed twice");

    buttons.press(272);
    buttons.press(273);
    expect(buttons.release(273), "second button release was not consumed");
    expect(buttons.release(272), "first button release was not consumed");
    buttons.press(274);
    buttons.clear();
    expect(!buttons.release(274), "clear did not drop consumed buttons");
}

static void testKeyOverrideReloads() {
    auto overridesFor = [](std::string key) {
        KeyOverrides overrides;
        overrides[static_cast<std::size_t>(EKeySet::CLOSE)] =
            std::vector<std::string>{std::move(key)};
        return overrides;
    };

    CKeyOverrideState state;
    state.configure(overridesFor("x"));
    expect(state.active() == overridesFor("x"), "configure outside a reload was not applied");

    state.beginReload();
    state.configure(overridesFor("y"));
    expect(state.active() == overridesFor("x"), "staged overrides applied before the reload ended");
    state.endReload(false);
    expect(state.active() == overridesFor("y"), "staged overrides were not committed");

    auto generation = state.generation();
    state.beginReload();
    state.endReload(true);
    expect(state.active() == overridesFor("y") && state.generation() == generation,
           "a reload that failed before configure() dropped the overrides");

    state.beginReload();
    state.configure(overridesFor("z"));
    state.endReload(true);
    expect(state.active() == overridesFor("z"),
           "configure() before a later reload error was not committed");

    state.beginReload();
    expect(state.active() == overridesFor("z"), "active overrides changed while reload was open");
    state.configure(overridesFor("a"));
    state.configure(overridesFor("b"));
    state.endReload(false);
    expect(state.active() == overridesFor("b"), "the last configure() during a reload did not win");

    state.beginReload();
    state.endReload(false);
    expect(state.active() == KeyOverrides{},
           "a successful reload without configure() kept the overrides");

    generation = state.generation();
    state.endReload(false);
    expect(state.generation() == generation, "a reload end without a begin changed overrides");

    state.beginReload();
    state.configure(overridesFor("staged"));
    state.reset();
    expect(state.active() == KeyOverrides{}, "reset did not clear overrides");
    state.configure(overridesFor("after-reset"));
    expect(state.active() == overridesFor("after-reset"), "reset did not leave reload staging");

    generation = state.generation();
    state.reset();
    expect(state.generation() == generation + 1, "reset did not bump the generation");
}

int main() {
    testKeyChords();
    testKeySetMetadata();
    testSplitAndResolveSpecs();
    testNavigationKeys();
    testBindingsModifierMasking();
    testFilterKeys();
    testConsumedKeys();
    testConsumedButtons();
    testKeyOverrideReloads();

    std::cout << "Key behavior tests passed\n";
}
