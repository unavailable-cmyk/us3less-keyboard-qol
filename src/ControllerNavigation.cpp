#include "ControllerNavigation.hpp"

#include <array>

#include "ControllerLayouts.hpp"

using namespace cocos2d;
using namespace geode;

namespace ukq {
namespace {

std::array<std::array<bool, 2>, 2> s_heldTriggers{};

} // namespace

bool isNavigationTrigger(enumKeyCodes key) {
    auto button = controllerKeyForPlayer(key, false);
    return button == CONTROLLER_LT || button == CONTROLLER_RT;
}

void trackNavigationTrigger(KeyboardInputData const& input) {
    using Action = KeyboardInputData::Action;
    if (input.action == Action::Repeat || !isNavigationTrigger(input.key)) return;
    auto right = controllerKeyForPlayer(input.key, false) == CONTROLLER_RT;
    s_heldTriggers[isSecondController(input.key)][right] = input.action == Action::Press;
}

bool navigationTriggersHeld(enumKeyCodes key) {
    auto const& held = s_heldTriggers[isSecondController(key)];
    return held[0] && held[1];
}

void resetNavigationTriggers() { s_heldTriggers = {}; }

std::optional<NavigationCommand> controllerNavigationCommand(enumKeyCodes key) {
    switch (controllerKeyForPlayer(key, false)) {
        case CONTROLLER_LB: return NavigationCommand::PreviousTab;
        case CONTROLLER_RB: return NavigationCommand::NextTab;
        case CONTROLLER_A: return NavigationCommand::Confirm;
        case CONTROLLER_Up: return NavigationCommand::Up;
        case CONTROLLER_Down: return NavigationCommand::Down;
        case CONTROLLER_Left: return NavigationCommand::Left;
        case CONTROLLER_Right: return NavigationCommand::Right;
        default: return std::nullopt;
    }
}

} // namespace ukq
