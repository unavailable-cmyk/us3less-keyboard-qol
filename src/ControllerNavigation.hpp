#pragma once

#include <optional>

#include <Geode/utils/Keyboard.hpp>
#include "MenuFocus.hpp"

namespace ukq {

// Retain the original setting key so existing enabled/disabled preferences carry over.
inline constexpr auto CONTROLLER_NAVIGATION_SETTING = "controller-home-navigation";

std::optional<NavigationCommand> controllerNavigationCommand(cocos2d::enumKeyCodes key);
bool isNavigationTrigger(cocos2d::enumKeyCodes key);
void trackNavigationTrigger(geode::KeyboardInputData const& input);
bool navigationTriggersHeld(cocos2d::enumKeyCodes key);
void resetNavigationTriggers();

} // namespace ukq
