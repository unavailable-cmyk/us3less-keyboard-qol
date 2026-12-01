#pragma once

#include <Geode/ui/Popup.hpp>

#include "SetupData.hpp"

namespace ukq {

struct KeyboardInputState;
enum class NavigationCommand;

void syncKeyboardSettingFromSetup(KeyboardType keyboard);
void onKeyboardSettingChanged(std::string const& value);
void updateInterfacePopup(cocos2d::CCScene* scene, SetupData data);
void openInterfacePopup(cocos2d::CCScene* scene, SetupData data, bool keyboardNavigation = false);
bool requestUKQInterface(cocos2d::CCScene* scene);
bool interfaceIsOpen();
bool bindingCaptureIsActive();
geode::ListenerResult handleInterfaceKeyboardInput(KeyboardInputState const& input);
void installInterfaceMouseInput();
void refreshInterfaceKeybinds();
void refreshInterfaceControllerPlayer();
bool navigateInterfaceWithController(NavigationCommand command);
bool navigateUKQWithKeyboard(NavigationCommand command);
bool scrollUKQWithKeyboard(cocos2d::CCPoint direction);
bool ownsUKQKeyboardMenu(cocos2d::CCNode* scope);
void enableUKQKeyboardMenu();

} // namespace ukq
