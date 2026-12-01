#pragma once

#include "MenuFocus.hpp"

namespace ukq {

bool navigateGameMenuWithKeyboard(NavigationCommand command);
bool scrollGameMenuWithKeyboard(cocos2d::CCPoint direction);
bool observeKeyboardNavigationHintKey(cocos2d::enumKeyCodes key);

} // namespace ukq
