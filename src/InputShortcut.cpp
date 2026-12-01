#include "InputShortcut.hpp"

#include <limits>
#include <unordered_set>
#include <utility>

#include <Geode/Geode.hpp>
#include <Geode/binding/PlatformToolbox.hpp>
#include <Geode/cocos/text_input_node/CCIMEDispatcher.h>
#include <Geode/utils/Keyboard.hpp>

#include "InterfacePopup.hpp"
#include "ControllerLayouts.hpp"
#include "ControllerNavigation.hpp"
#include "GameMenuNavigation.hpp"
#include "KeybindRegistry.hpp"
#include "KeyboardInputState.hpp"

using namespace geode::prelude;

namespace ukq {
namespace {

constexpr uint8_t SHORTCUT_MODIFIERS =
    KeyboardModifier::Control | KeyboardModifier::Alt | KeyboardModifier::Shift;

bool s_shortcutLatched = false;
bool s_ctrlTabCaptured = false;
std::optional<Keybind> s_customShortcut;
std::unordered_set<cocos2d::enumKeyCodes> s_recordedKeys;
std::unordered_set<cocos2d::enumKeyCodes> s_controllerShortcutKeys;
std::unordered_set<cocos2d::enumKeyCodes> s_navigationKeys;
std::optional<bool> s_recentGamepad;
bool s_controllerTwo = false;
constexpr int RECORDING_PRIORITY = std::numeric_limits<int>::min();

void readSavedShortcut() {
    auto mod = Mod::get();
    if (!mod || !mod->getSavedValue<bool>("opening-shortcut-custom", false)) {
        s_customShortcut.reset();
        return;
    }
    auto value = mod->getSavedValue<std::string>("opening-shortcut-key", "");
    auto parsed = Keybind::fromString(value);
    if (parsed) s_customShortcut = parsed.unwrap();
    else s_customShortcut.reset();
}

bool matchesShortcut(KeyboardInputState const& input) {
    auto const& data = input.event;
    if (isControllerKey(data.key)) return false;
    using Action = KeyboardInputData::Action;
    if (s_customShortcut) {
        if (data.action == Action::Release && data.key == s_customShortcut->key) s_shortcutLatched = false;
        return !input.altGr && data.action == Action::Press && !s_shortcutLatched &&
            data.key == s_customShortcut->key && (data.modifiers.value & 0x0f) == s_customShortcut->modifiers.value;
    }

    if ((input.held.value & SHORTCUT_MODIFIERS) != SHORTCUT_MODIFIERS) {
        s_shortcutLatched = false;
        return false;
    }
    return !input.altGr && data.action == Action::Press && !s_shortcutLatched &&
        (input.changedModifier & SHORTCUT_MODIFIERS) != 0;
}

std::optional<NavigationCommand> keyboardNavigationCommand(KeyboardInputData const& data) {
    if (data.modifiers) return std::nullopt;
    switch (data.key) {
        case KEY_Up: case KEY_ArrowUp: return NavigationCommand::Up;
        case KEY_Down: case KEY_ArrowDown: return NavigationCommand::Down;
        case KEY_Left: case KEY_ArrowLeft: return NavigationCommand::Left;
        case KEY_Right: case KEY_ArrowRight: return NavigationCommand::Right;
        case KEY_Enter: case KEY_NumEnter: return NavigationCommand::Confirm;
        default: return std::nullopt;
    }
}

} // namespace

bool preferControllerInput() {
    if (s_recentGamepad) return *s_recentGamepad;
#ifdef GEODE_IS_DESKTOP
    return PlatformToolbox::isControllerConnected();
#else
    return false;
#endif
}

bool controllerOpeningShortcutEnabled() {
    return Mod::get()->getSettingValue<bool>("controller-open-shortcut");
}

bool preferredControllerPlayerTwo() { return s_controllerTwo; }

void installKeyboardInput() {
    readSavedShortcut();
    // Geode dispatches key-specific listeners before its generic keyboard
    // listeners, including the dispatcher that falls back to plain Tab bindings.
    KeyboardInputEvent(KEY_Tab).listen([](KeyboardInputData& data) -> ListenerResult {
        using Action = KeyboardInputData::Action;
        if (data.action == Action::Release) {
            return std::exchange(s_ctrlTabCaptured, false) ? ListenerResult::Stop : ListenerResult::Propagate;
        }
        if (data.action == Action::Press) {
            auto input = trackKeyboardInput(data);
            s_ctrlTabCaptured = !input.altGr && input.held == KeyboardModifier::Control &&
                navigateGameMenuWithKeyboard(NavigationCommand::ToggleKeyboard);
            if (s_ctrlTabCaptured) observeKeyboardNavigationHintKey(data.key);
        }
        return s_ctrlTabCaptured ? ListenerResult::Stop : ListenerResult::Propagate;
    }, RECORDING_PRIORITY).leak();

    KeyboardInputEvent().listen([](KeyboardInputData& data) -> ListenerResult {
        using Action = KeyboardInputData::Action;
        auto recording = bindingCaptureIsActive();
        auto gamepad = isControllerKey(data.key);
        if (gamepad) trackNavigationTrigger(data);
        if (gamepad && data.action == Action::Press && !recording) {
            s_recentGamepad = true;
            s_controllerTwo = isSecondController(data.key);
        }
        if (s_controllerShortcutKeys.contains(data.key)) {
            if (data.action == Action::Release) s_controllerShortcutKeys.erase(data.key);
            return ListenerResult::Stop;
        }
        if (s_navigationKeys.contains(data.key)) {
            if (data.action == Action::Release) s_navigationKeys.erase(data.key);
            if (data.action != Action::Press) return ListenerResult::Stop;
            s_navigationKeys.erase(data.key);
        }
        if (!gamepad && data.action == Action::Press) {
            if (!recording && data.key != KEY_None && !isModifierKey(data.key) && observeKeyboardNavigationHintKey(data.key)) {
                s_navigationKeys.insert(data.key);
                return ListenerResult::Stop;
            }
            auto command = keyboardNavigationCommand(data);
            if (command && navigateGameMenuWithKeyboard(*command)) {
                s_navigationKeys.insert(data.key);
                return ListenerResult::Stop;
            }
        }
        if (gamepad && data.action == Action::Press && interfaceIsOpen() && navigationTriggersHeld(data.key) &&
            Mod::get()->getSettingValue<bool>(CONTROLLER_NAVIGATION_SETTING)) {
            auto command = controllerNavigationCommand(data.key);
            if (command && navigateInterfaceWithController(*command)) {
                s_navigationKeys.insert(data.key);
                return ListenerResult::Stop;
            }
        }
        if (isControllerShortcut(data.key) && data.action == Action::Press && !recording &&
            controllerOpeningShortcutEnabled() && !CCIMEDispatcher::sharedDispatcher()->hasDelegate() &&
            requestUKQInterface(CCDirector::get()->getRunningScene())) {
            s_controllerShortcutKeys.insert(data.key);
            return ListenerResult::Stop;
        }
        auto wasRecorded = s_recordedKeys.contains(data.key);
        if (!recording && data.action == Action::Press) {
            // A new press is independent if the platform missed an earlier release.
            s_recordedKeys.erase(data.key);
            return ListenerResult::Propagate;
        }
        if (!recording && !wasRecorded) return ListenerResult::Propagate;

        if (data.action == Action::Release) s_recordedKeys.erase(data.key);
        if (recording && data.action == Action::Press) s_recordedKeys.insert(data.key);
        auto input = trackKeyboardInput(data);
        if (!input.synthetic && matchesShortcut(input)) s_shortcutLatched = true;
        handleInterfaceKeyboardInput(input);
        return ListenerResult::Stop;
    }, RECORDING_PRIORITY).leak();

    ScrollWheelEvent().listen([](double, double) -> ListenerResult {
        return bindingCaptureIsActive() ? ListenerResult::Stop : ListenerResult::Propagate;
    }, RECORDING_PRIORITY).leak();

    KeyboardInputEvent().listen([](KeyboardInputData& data) -> ListenerResult {
        auto input = trackKeyboardInput(data);
        if (!input.synthetic && !isControllerKey(data.key) && data.action == KeyboardInputData::Action::Press &&
            !isModifierKey(data.key) && data.key != KEY_Escape && !CCIMEDispatcher::sharedDispatcher()->hasDelegate()) {
            s_recentGamepad = false;
        }
        if (!input.synthetic && matchesShortcut(input)) {
            s_shortcutLatched = true;
            if (!bindingCaptureIsActive() && Mod::get()->getSavedValue<bool>("opening-shortcut-enabled", true) &&
                !CCIMEDispatcher::sharedDispatcher()->hasDelegate()) {
                auto suppressEvent = s_customShortcut.has_value() || interfaceIsOpen();
                s_recentGamepad = false;
                requestUKQInterface(CCDirector::get()->getRunningScene());
                return suppressEvent ? ListenerResult::Stop : ListenerResult::Propagate;
            }
        }
        return handleInterfaceKeyboardInput(input);
    }).leak();
}

void setCustomOpeningShortcut(std::optional<Keybind> shortcut) {
    s_customShortcut = std::move(shortcut);
    s_shortcutLatched = false;
}

} // namespace ukq
