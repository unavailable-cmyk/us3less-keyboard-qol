#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <Geode/utils/Keyboard.hpp>
#include <Geode/loader/SettingV3.hpp>

namespace ukq {

struct NativeBinding {
    int action;
    std::optional<int> chord;
    bool editable;
};

struct BindingEntry {
    std::string modID;
    std::string owner;
    std::string settingKey;
    std::string action;
    std::string description;
    std::string context;
    geode::KeybindCategory category = geode::KeybindCategory::Universal;
    geode::Keybind keybind;
    size_t index = 0;
    bool hasBinding = true;
    std::optional<NativeBinding> native;
};

std::vector<BindingEntry> allBindings();
bool bindingUsesKey(BindingEntry const& entry, cocos2d::enumKeyCodes key);
std::string bindingShortcut(BindingEntry const& entry);
std::vector<BindingEntry> conflictsFor(BindingEntry const& binding);
std::vector<BindingEntry> conflictsFor(BindingEntry const& binding, std::vector<BindingEntry> const& all);
std::vector<BindingEntry const*> conflictingBindings(std::vector<BindingEntry> const& all);
bool replaceBinding(BindingEntry const& entry, geode::Keybind replacement);
bool appendBinding(BindingEntry const& entry, geode::Keybind replacement);
bool removeBinding(BindingEntry const& entry);
bool resetBinding(BindingEntry const& entry);
cocos2d::enumKeyCodes keyCodeForLegend(std::string_view legend);
bool isModifierKey(cocos2d::enumKeyCodes key);
bool isSystemShortcut(geode::Keybind const& binding);

} // namespace ukq
