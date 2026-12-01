#include "KeybindRegistry.hpp"
#include "ControllerLayouts.hpp"
#include "NativeBindings.hpp"

#include <algorithm>
#include <string_view>
#include <unordered_set>

#include <Geode/Geode.hpp>

using namespace geode::prelude;
using namespace cocos2d;

namespace ukq {
namespace {

std::shared_ptr<KeybindSettingV3> findSetting(std::string_view modID, std::string_view key) {
    auto mod = Loader::get()->getLoadedMod(modID);
    if (!mod || !mod->isLoaded()) return nullptr;
    return typeinfo_pointer_cast<KeybindSettingV3>(mod->getSetting(key));
}

bool contextsOverlap(KeybindCategory a, KeybindCategory b) {
    return a == KeybindCategory::Universal || b == KeybindCategory::Universal || a == b;
}

bool bindingsConflict(BindingEntry const& a, BindingEntry const& b) {
    if (!a.hasBinding || !b.hasBinding || a.keybind != b.keybind || !contextsOverlap(a.category, b.category)) return false;
    return a.index != b.index || a.modID != b.modID || a.settingKey != b.settingKey;
}

enumKeyCodes normalizedKey(enumKeyCodes key) {
    switch (key) {
        case KEY_LeftControl: case KEY_RightControl: return KEY_Control;
        case KEY_LeftShift: case KEY_RightShift: return KEY_Shift;
        case KEY_LeftMenu: case KEY_RightMenu: return KEY_Alt;
        case KEY_RightWindowsKey: return KEY_LeftWindowsKey;
        default: return key;
    }
}

std::string contextName(KeybindCategory category) {
    switch (category) {
        case KeybindCategory::Gameplay: return "Gameplay";
        case KeybindCategory::Editor: return "Editor";
        case KeybindCategory::Universal: default: return "Universal";
    }
}

} // namespace

std::vector<BindingEntry> allBindings() {
    std::vector<BindingEntry> result;
    appendNativeBindings(result);
    std::unordered_set<KeybindSettingV3*> seen;
    for (auto* mod : Loader::get()->getAllMods()) {
        if (!mod || !mod->isLoaded()) continue;

        for (auto const& key : mod->getSettingKeys()) {
            auto setting = typeinfo_pointer_cast<KeybindSettingV3>(mod->getSetting(key));
            if (!setting || !seen.insert(setting.get()).second) continue;
            auto owner = setting->getMod();
            if (!owner || !owner->isLoaded()) continue;
            auto settingKey = setting->getKey();
            auto category = setting->getCategory().value_or(KeybindCategory::Universal);
            auto values = setting->getValue();
            auto description = setting->getDescription().value_or("");
            auto name = setting->getDisplayName();
            if (values.empty()) {
                result.push_back({
                    std::string(owner->getID()), std::string(owner->getName()), settingKey,
                    name, description, contextName(category), category,
                    Keybind{KEY_None, KeyboardModifier::None}, 0, false
                });
            }
            for (size_t i = 0; i < values.size(); ++i) {
                result.push_back({
                    std::string(owner->getID()), std::string(owner->getName()), settingKey,
                    name, description, contextName(category), category, values[i], i, true
                });
            }
        }
    }
    return result;
}

bool bindingUsesKey(BindingEntry const& entry, enumKeyCodes key) {
    if (!entry.hasBinding) return false;
    auto normalized = normalizedKey(key);
    if (normalizedKey(entry.keybind.key) == normalized) return true;
    auto modifiers = entry.keybind.modifiers.value;
    switch (normalized) {
        case KEY_Control: return (modifiers & KeyboardModifier::Control) != 0;
        case KEY_Alt: return (modifiers & KeyboardModifier::Alt) != 0;
        case KEY_Shift: return (modifiers & KeyboardModifier::Shift) != 0;
        case KEY_LeftWindowsKey: return (modifiers & KeyboardModifier::Super) != 0;
        default: return false;
    }
}

std::string bindingShortcut(BindingEntry const& entry) {
    if (entry.native && entry.native->chord) return nativeShortcut(*entry.native->chord);
    return inputBindingName(entry.keybind);
}

std::vector<BindingEntry> conflictsFor(BindingEntry const& binding) {
    return conflictsFor(binding, allBindings());
}

std::vector<BindingEntry> conflictsFor(BindingEntry const& binding, std::vector<BindingEntry> const& all) {
    std::vector<BindingEntry> conflicts;
    for (auto const& other : all) {
        if (bindingsConflict(binding, other)) conflicts.push_back(other);
    }
    return conflicts;
}

std::vector<BindingEntry const*> conflictingBindings(std::vector<BindingEntry> const& all) {
    std::vector<BindingEntry const*> result;
    for (auto const& entry : all) {
        if (entry.hasBinding && std::ranges::any_of(all, [&](auto const& other) { return bindingsConflict(entry, other); })) {
            result.push_back(&entry);
        }
    }
    return result;
}

bool replaceBinding(BindingEntry const& entry, Keybind replacement) {
    if (entry.native) return writeNativeBinding(*entry.native, replacement);
    auto setting = findSetting(entry.modID, entry.settingKey);
    if (!setting) return false;
    auto values = setting->getValue();
    if (entry.hasBinding) {
        if (entry.index >= values.size() || values[entry.index] != entry.keybind) return false;
        if (values[entry.index] != replacement && std::ranges::contains(values, replacement)) return false;
        values[entry.index] = replacement;
    } else {
        values.push_back(replacement);
    }
    setting->setValue(std::move(values));
    return true;
}

bool appendBinding(BindingEntry const& entry, Keybind replacement) {
    if (entry.native) return writeNativeBinding(*entry.native, replacement, true);
    auto setting = findSetting(entry.modID, entry.settingKey);
    if (!setting) return false;
    auto values = setting->getValue();
    if (std::ranges::find(values, replacement) != values.end()) return false;
    values.push_back(replacement);
    setting->setValue(std::move(values));
    return true;
}

bool removeBinding(BindingEntry const& entry) {
    if (entry.native) return writeNativeBinding(*entry.native, std::nullopt);
    auto setting = findSetting(entry.modID, entry.settingKey);
    if (!setting) return false;
    auto values = setting->getValue();
    if (!entry.hasBinding || entry.index >= values.size()) return false;
    values.erase(values.begin() + static_cast<std::ptrdiff_t>(entry.index));
    setting->setValue(std::move(values));
    return true;
}

bool resetBinding(BindingEntry const& entry) {
    if (entry.native) return false;
    auto setting = findSetting(entry.modID, entry.settingKey);
    if (!setting) return false;
    setting->reset();
    return true;
}

enumKeyCodes keyCodeForLegend(std::string_view legend) {
    if (legend.size() == 1) {
        auto c = legend.front();
        if (c >= 'A' && c <= 'Z') return static_cast<enumKeyCodes>(KEY_A + c - 'A');
        if (c >= '0' && c <= '9') return static_cast<enumKeyCodes>(KEY_Zero + c - '0');
        switch (c) {
            case '`': return KEY_GraveAccent;
            case '-': return KEY_OEMMinus;
            case '=': return KEY_OEMEqual;
            case '[': return KEY_LeftBracket;
            case ']': return KEY_RightBracket;
            case '\\': return KEY_Backslash;
            case ';': return KEY_Semicolon;
            case '\'': return KEY_Apostrophe;
            case ',': return KEY_OEMComma;
            case '.': return KEY_OEMPeriod;
            case '/': return KEY_Slash;
            default: break;
        }
    }

    if (legend.size() >= 2 && legend.front() == 'F') {
        int number = 0;
        for (char c : legend.substr(1)) {
            if (c < '0' || c > '9') return KEY_None;
            number = number * 10 + c - '0';
        }
        if (number >= 1 && number <= 24) return static_cast<enumKeyCodes>(KEY_F1 + number - 1);
    }

    if (legend == "Esc") return KEY_Escape;
    if (legend == "Bksp") return KEY_Backspace;
    if (legend == "Tab") return KEY_Tab;
    if (legend == "Caps") return KEY_CapsLock;
    if (legend == "Enter") return KEY_Enter;
    if (legend == "Shift") return KEY_Shift;
    if (legend == "Ctrl") return KEY_Control;
    if (legend == "Alt") return KEY_Alt;
    if (legend == "Win") return KEY_LeftWindowsKey;
    if (legend == "Menu") return KEY_ApplicationsKey;
    if (legend == "Del") return KEY_Delete;
    if (legend == "Ins") return KEY_Insert;
    if (legend == "Home") return KEY_Home;
    if (legend == "End") return KEY_End;
    if (legend == "PgUp") return KEY_PageUp;
    if (legend == "PgDn") return KEY_PageDown;
    if (legend == "Left") return KEY_Left;
    if (legend == "Right") return KEY_Right;
    if (legend == "Up") return KEY_Up;
    if (legend == "Down") return KEY_Down;
    if (legend == "Num") return KEY_Numlock;
    if (legend == "Space") return KEY_Space;
    return KEY_None;
}

bool isModifierKey(enumKeyCodes key) {
    switch (key) {
        case KEY_Shift: case KEY_LeftShift: case KEY_RightShift:
        case KEY_Control: case KEY_LeftControl: case KEY_RightControl:
        case KEY_Alt: case KEY_LeftMenu: case KEY_RightMenu:
        case KEY_LeftWindowsKey: case KEY_RightWindowsKey:
            return true;
        default: return false;
    }
}

bool isSystemShortcut(Keybind const& binding) {
    return (binding.modifiers & KeyboardModifier::Alt) &&
        (binding.key == KEY_Tab || binding.key == KEY_F4);
}

} // namespace ukq
