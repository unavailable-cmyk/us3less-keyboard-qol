#include "ControllerLayouts.hpp"

#include <algorithm>

#include <Geode/loader/Mod.hpp>

using namespace cocos2d;

namespace ukq {
namespace {

constexpr std::array profiles{
    ControllerProfile{ControllerModel::XboxSeries, "Xbox Series / One", false, {"A", "B", "Y", "X", "LB", "RB", "LT", "RT", "View", "Menu"}},
    ControllerProfile{ControllerModel::Xbox360, "Xbox 360", false, {"A", "B", "Y", "X", "LB", "RB", "LT", "RT", "Back", "Start"}},
    ControllerProfile{ControllerModel::DualShock4, "DualShock 4", true, {"×", "○", "△", "□", "L1", "R1", "L2", "R2", "Share", "Options"}},
    ControllerProfile{ControllerModel::DualSense, "DualSense", true, {"×", "○", "△", "□", "L1", "R1", "L2", "R2", "Create", "Options"}},
    ControllerProfile{ControllerModel::SwitchPro, "Switch Pro", false, {"B", "A", "X", "Y", "L", "R", "ZL", "ZR", "−", "+"}},
    ControllerProfile{ControllerModel::JoyConGrip, "Joy-Con Grip", false, {"B", "A", "X", "Y", "L", "R", "ZL", "ZR", "−", "+"}},
};

} // namespace

ControllerProfile const& controllerProfile(ControllerModel model) { return profiles[static_cast<size_t>(model)]; }

ControllerModel nextControllerModel(ControllerModel model) {
    return profiles[(static_cast<size_t>(model) + 1) % profiles.size()].model;
}

ControllerModel configuredControllerModel() {
    auto value = geode::Mod::get()->getSettingValue<std::string>("controller-model");
    auto profile = std::ranges::find(profiles, value, &ControllerProfile::name);
    return profile == profiles.end() ? ControllerModel::XboxSeries : profile->model;
}

bool isControllerKey(enumKeyCodes key) {
    return (key >= CONTROLLER_A && key <= CONTROLLER2_RTHUMBSTICK_RIGHT) ||
        (key >= CONTROLLER_L3 && key <= CONTROLLER2_R3);
}

bool isSecondController(enumKeyCodes key) { return isControllerKey(key) && (static_cast<int>(key) & 1) == 0; }

enumKeyCodes controllerKeyForPlayer(enumKeyCodes key, bool second) {
    if (!isControllerKey(key) || isSecondController(key) == second) return key;
    return static_cast<enumKeyCodes>(static_cast<int>(key) + (second ? 1 : -1));
}

bool isControllerShortcut(enumKeyCodes key) { return key == CONTROLLER_L3 || key == CONTROLLER2_L3; }

std::string_view controllerLegend(ControllerModel model, enumKeyCodes key) {
    auto const& legend = controllerProfile(model).legends;
    switch (controllerKeyForPlayer(key, false)) {
        case CONTROLLER_A: return legend[0];
        case CONTROLLER_B: return legend[1];
        case CONTROLLER_Y: return legend[2];
        case CONTROLLER_X: return legend[3];
        case CONTROLLER_LB: return legend[4];
        case CONTROLLER_RB: return legend[5];
        case CONTROLLER_LT: return legend[6];
        case CONTROLLER_RT: return legend[7];
        case CONTROLLER_Back: return legend[8];
        case CONTROLLER_Start: return legend[9];
        case CONTROLLER_L3: return "L3";
        case CONTROLLER_R3: return "R3";
        case CONTROLLER_Up: return "D-pad ↑";
        case CONTROLLER_Down: return "D-pad ↓";
        case CONTROLLER_Left: return "D-pad ←";
        case CONTROLLER_Right: return "D-pad →";
        case CONTROLLER_LTHUMBSTICK_UP: return "LS ↑";
        case CONTROLLER_LTHUMBSTICK_DOWN: return "LS ↓";
        case CONTROLLER_LTHUMBSTICK_LEFT: return "LS ←";
        case CONTROLLER_LTHUMBSTICK_RIGHT: return "LS →";
        case CONTROLLER_RTHUMBSTICK_UP: return "RS ↑";
        case CONTROLLER_RTHUMBSTICK_DOWN: return "RS ↓";
        case CONTROLLER_RTHUMBSTICK_LEFT: return "RS ←";
        case CONTROLLER_RTHUMBSTICK_RIGHT: return "RS →";
        default: return {};
    }
}

std::string inputBindingName(geode::Keybind const& binding) {
    if (!isControllerKey(binding.key)) return binding.toString();
    auto name = std::string(controllerLegend(configuredControllerModel(), binding.key));
    if (isSecondController(binding.key)) name += " (P2)";
    return name;
}

} // namespace ukq
