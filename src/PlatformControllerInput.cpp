#include <Geode/platform/platform.hpp>

#ifdef GEODE_IS_WINDOWS
#include <array>

#include <Geode/Geode.hpp>
#include <Geode/modify/CCApplication.hpp>
#include <Geode/cocos/platform/win32/CXBOXController.h>
#include <Geode/utils/Keyboard.hpp>
#include <Xinput.h>

using namespace geode::prelude;

class $modify(UKQWindowsStickClicks, CCApplication) {
    static void onModify(auto& self) {
        (void) self.setHookPriority("cocos2d::CCApplication::updateControllerKeys", Priority::Early);
    }

    void updateControllerKeys(CXBOXController* controller, int player) {
        CCApplication::updateControllerKeys(controller, player);
        // Geode 6 already polls XInput and publishes the other controller inputs.
        // Reuse that snapshot and supply only the two missing stick-click edges.
        static std::array<unsigned short, 2> lastButtons{};
        auto second = player > 1;
        auto& previous = lastButtons[second];
        auto buttons = controller && controller->m_controllerConnected ? controller->m_xinputState.m_buttons : 0;
        auto changed = std::exchange(previous, static_cast<unsigned short>(buttons)) ^ buttons;
        auto dispatch = [&](unsigned short mask, enumKeyCodes key) {
            if (!(changed & mask)) return;
            auto pressed = (buttons & mask) != 0;
            KeyboardInputData data(key, pressed ? KeyboardInputData::Action::Press : KeyboardInputData::Action::Release,
                {}, utils::getInputTimestamp(), KeyboardModifier::None);
            if (KeyboardInputEvent(key).send(data) == ListenerResult::Propagate) {
                CCKeyboardDispatcher::get()->dispatchKeyboardMSG(key, pressed, false, data.timestamp);
            }
        };
        dispatch(XINPUT_GAMEPAD_LEFT_THUMB, second ? CONTROLLER2_L3 : CONTROLLER_L3);
        dispatch(XINPUT_GAMEPAD_RIGHT_THUMB, second ? CONTROLLER2_R3 : CONTROLLER_R3);
    }
};
#elif defined(GEODE_IS_MACOS)

#include <Geode/Geode.hpp>
#include <Geode/modify/CCKeyboardDispatcher.hpp>

#include "ControllerLayouts.hpp"

using namespace geode::prelude;

class $modify(UKQMacControllerInput, CCKeyboardDispatcher) {
    bool dispatchKeyboardMSG(enumKeyCodes key, bool down, bool repeat, double timestamp) {
        // Geode's macOS event path covers Cocoa keyboard events. GD can
        // deliver controller buttons straight to Cocos instead.
        if (ukq::isControllerKey(key)) {
            using Action = KeyboardInputData::Action;
            auto action = !down ? Action::Release : repeat ? Action::Repeat : Action::Press;
            KeyboardInputData data(key, action, {}, timestamp, KeyboardModifier::None);
            if (KeyboardInputEvent(key).send(data) == ListenerResult::Stop) return true;
        }
        return CCKeyboardDispatcher::dispatchKeyboardMSG(key, down, repeat, timestamp);
    }
};
#endif
