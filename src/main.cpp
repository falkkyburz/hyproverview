#define WLR_USE_UNSTABLE

#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/config/ConfigManager.hpp>
#include <hyprland/src/config/values/types/ColorValue.hpp>
#include <hyprland/src/config/values/types/FloatValue.hpp>
#include <hyprland/src/config/values/types/IntValue.hpp>
#include <hyprland/src/config/values/types/StringValue.hpp>
#include <hyprland/src/debug/log/Logger.hpp>
#include <hyprland/src/event/EventBus.hpp>
#include <hyprland/src/plugins/PluginAPI.hpp>
#include <hyprland/src/render/OpenGL.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/sessionLock/SessionLockManager.hpp>
#include "session.hpp"

#include <stdexcept>
#include <string>

#include "dispatcher.hpp"
#include "globals.hpp"
#include "lua_api.hpp"
#include "render/render.hpp"
#include "settings.hpp"
#include "ui/overview.hpp"

static CHyprSignalListener renderStage;
static CHyprSignalListener sessionLocked;
static CHyprSignalListener monitorRemoved;
static CHyprSignalListener configPreReload;
static CHyprSignalListener configReloaded;
static CHyprSignalListener keyboardKey;
static CHyprSignalListener mouseButton;
static CHyprSignalListener mouseAxis;

bool                       overviewSessionAllowed() {
    const auto& manager = SessionLock::mgr();
    return manager && !manager->isSessionLocked();
}

static void discardSessionState() {
    clearConsumedInput();
    if (Overview::controller().active())
        closeOverviewImmediately();
}

APICALL EXPORT std::string PLUGIN_API_VERSION() {
    return HYPRLAND_API_VERSION;
}

static bool addConfigValue(const SP<Config::Values::IValue>& value) {
    const auto RET = Config::mgr()->registerPluginValue(PHANDLE, value);
    if (!RET) {
        LOG(Log::ERR, "[hyproverview] failed to register plugin value \"{}\": {}", value->name(),
            RET.error());
        return false;
    }

    return true;
}

APICALL EXPORT PLUGIN_DESCRIPTION_INFO PLUGIN_INIT(HANDLE handle) {
    PHANDLE = handle;

    const std::string HASH        = __hyprland_api_get_hash();
    const std::string CLIENT_HASH = __hyprland_api_get_client_hash();

    if (HASH != CLIENT_HASH) {
        // Avoid calling into the plugin notification API with an incompatible ABI.
        throw std::runtime_error("[hyproverview] Version mismatch");
    }

#define REGISTER_SETTING(factory, valueType, name, key, description, initial, options)             \
    addConfigValue(makeShared<Config::Values::factory>("plugin:hyproverview:" key, description,    \
                                                       initial, options));
    HYPRO_SETTINGS(REGISTER_SETTING)
#undef REGISTER_SETTING

    if (!SessionLock::mgr())
        throw std::runtime_error("[hyproverview] Session lock manager unavailable");
    sessionLocked = SessionLock::mgr()->m_events.lock.listen(discardSessionState);

    if (!initializeRenderHooks()) {
        HyprlandAPI::addNotification(PHANDLE,
                                     "[hyproverview] Failed to install required render hooks",
                                     CHyprColor{1.0, 0.2, 0.2, 1.0}, 5000);
        throw std::runtime_error("[hyproverview] Failed to install required render hooks");
    }

    renderStage =
        Event::bus()->m_events.render.stage.listen([](const Event::SRenderStageEvent& event) {
            if (event.stage != RENDER_LAST_MOMENT || !event.context)
                return;

            if (!overviewActive())
                return;

            if (auto view = Overview::controller().forMonitor(event.monitor))
                view->render(event.context->get());

            render_debug_overlay_after_overview(event.context->get());
        });

    monitorRemoved = Event::bus()->m_events.monitor.removed.listen([](const PHLMONITOR& monitor) {
        if (Overview::controller().forMonitor(monitor))
            closeOverviewImmediately();
    });

    configPreReload =
        Event::bus()->m_events.config.preReload.listen([] { Hypro::keyOverrides().beginReload(); });
    configReloaded = Event::bus()->m_events.config.reloaded.listen(
        [] { Hypro::keyOverrides().endReload(!Config::mgr()->getErrors().empty()); });

    HyprlandAPI::addDispatcherV2(PHANDLE, "hyproverview:overview", ::onHyproDispatcher);
    HyprlandAPI::addLuaFunction(PHANDLE, "hyproverview", "overview", ::luaHyproOverview);
    HyprlandAPI::addLuaFunction(PHANDLE, "hyproverview", "navigate", ::luaHyproNavigate);
    HyprlandAPI::addLuaFunction(PHANDLE, "hyproverview", "configure", ::luaHyproConfigure);

    keyboardKey = Event::bus()->m_events.input.keyboard.key.listen(
        [](const IKeyboard::SKeyEvent& event, Event::SCallbackInfo& info) {
            if (overviewSessionAllowed())
                handleOverviewKey(event, info);
        });
    mouseButton = Event::bus()->m_events.input.mouse.button.listen(
        [](const IPointer::SButtonEvent& event, Event::SCallbackInfo& info) {
            if (overviewSessionAllowed())
                handleOverviewButton(event, info);
        });
    mouseAxis = Event::bus()->m_events.input.mouse.axis.listen(
        [](const IPointer::SAxisEvent& event, Event::SCallbackInfo& info) {
            if (overviewSessionAllowed())
                handleOverviewAxis(event, info);
        });
    HyprlandAPI::reloadConfig();

    HyprlandAPI::addNotification(PHANDLE, "[hyproverview] Overview initialized",
                                 CHyprColor{0.2, 1.0, 0.2, 1.0}, 5000);
    return {"hyproverview", "Workspace tape and window overview for Hyprland",
            "Hyproverview contributors", HYPROVERVIEW_VERSION};
}

APICALL EXPORT void PLUGIN_EXIT() {
    sessionLocked.reset();
    renderStage.reset();
    monitorRemoved.reset();
    configPreReload.reset();
    configReloaded.reset();
    keyboardKey.reset();
    mouseButton.reset();
    mouseAxis.reset();
    resetOverviewInput();
    closeOverviewImmediately();
    shutdownRenderHooks();
}
