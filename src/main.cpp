#include <Geode/Geode.hpp>

#include <array>
#include <utility>

#include "InputShortcut.hpp"
#include "ControllerNavigation.hpp"
#include "GameMenuNavigation.hpp"
#include "InterfacePopup.hpp"
#include "SetupPopup.hpp"

using namespace geode::prelude;

$on_mod(Loaded) {
    ukq::installKeyboardInput();
    ukq::installInterfaceMouseInput();

    const std::array<std::pair<const char*, CCPoint>, 4> scrollBindings{{
        {"scroll-up", {0.f, 1.f}},
        {"scroll-down", {0.f, -1.f}},
        {"scroll-left", {-1.f, 0.f}},
        {"scroll-right", {1.f, 0.f}},
    }};
    for (auto const& [setting, direction] : scrollBindings) {
        KeybindSettingPressedEventV3(Mod::get(), setting).listen(
            [direction](Keybind const&, bool down, bool, double) {
                return down && ukq::scrollGameMenuWithKeyboard(direction) ? ListenerResult::Stop : ListenerResult::Propagate;
            }
        ).leak();
    }

    listenForSettingChanges<std::string>("keyboard-type", [](std::string value) {
        ukq::onKeyboardSettingChanged(value);
    }, Mod::get());

    listenForSettingChanges<std::string>("controller-model", [](std::string const&) {
        ukq::refreshInterfaceKeybinds();
    }, Mod::get());

    listenForSettingChanges<bool>("controller-open-shortcut", [](bool) {
        ukq::refreshInterfaceKeybinds();
    }, Mod::get());

    listenForSettingChanges<std::string>("controller-player", [](std::string const&) {
        ukq::refreshInterfaceControllerPlayer();
    }, Mod::get());

    listenForSettingChanges<bool>(ukq::CONTROLLER_NAVIGATION_SETTING, [](bool) {
        ukq::refreshInterfaceKeybinds();
    }, Mod::get());

    listenForAllSettingChanges([](std::string_view, std::shared_ptr<SettingV3> setting) {
        if (typeinfo_pointer_cast<KeybindSettingV3>(setting)) {
            ukq::refreshInterfaceKeybinds();
        }
    }, nullptr);

    ModStateEvent().listen([](ModEventType, Mod*) {
        ukq::refreshInterfaceKeybinds();
    }).leak();

    ButtonSettingPressedEventV3(Mod::get(), "setup").listen([](std::string_view buttonKey) {
        if (buttonKey != "reopen") return;

        auto scene = CCDirector::get()->getRunningScene();
        ukq::reopenSetupPopup(scene);
    }).leak();
}
