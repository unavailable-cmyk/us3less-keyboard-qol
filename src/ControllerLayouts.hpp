#pragma once

#include <array>
#include <string>
#include <string_view>

#include <Geode/utils/Keyboard.hpp>

namespace ukq {

enum class ControllerModel { XboxSeries, Xbox360, DualShock4, DualSense, SwitchPro, JoyConGrip };

struct ControllerProfile {
    ControllerModel model;
    std::string_view name;
    bool symmetricSticks;
    // South, east, north, west, shoulder pair, trigger pair, then back and start.
    std::array<std::string_view, 10> legends;
};

ControllerProfile const& controllerProfile(ControllerModel model);
ControllerModel configuredControllerModel();
ControllerModel nextControllerModel(ControllerModel model);
bool isControllerKey(cocos2d::enumKeyCodes key);
bool isSecondController(cocos2d::enumKeyCodes key);
cocos2d::enumKeyCodes controllerKeyForPlayer(cocos2d::enumKeyCodes key, bool second);
bool isControllerShortcut(cocos2d::enumKeyCodes key);
std::string_view controllerLegend(ControllerModel model, cocos2d::enumKeyCodes key);
std::string inputBindingName(geode::Keybind const& binding);

} // namespace ukq
