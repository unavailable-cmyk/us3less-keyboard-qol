#include "NativeBindings.hpp"
#include "ControllerLayouts.hpp"

#include <algorithm>
#include <set>

#ifdef GEODE_IS_DESKTOP
#include <Geode/Enums.hpp>
#include <Geode/binding/GJKeybindManager.hpp>
#include <Geode/binding/KeybindingsLayer.hpp>
#endif

using namespace geode;
using namespace cocos2d;

namespace ukq {
namespace {

#ifdef GEODE_IS_DESKTOP
bool isRobTopAction(int action) {
    // These are also Geode 6's allocation boundaries. Geode action names can
    // be returned by actionToString, so a successful name lookup isn't proof of ownership.
    auto inRange = [action](GJActionID first, GJActionID last) {
        return action >= static_cast<int>(first) && action <= static_cast<int>(last);
    };
    return inRange(GJActionID::MusicVolumeUp, GJActionID::SFXVolumeDown) ||
        inRange(GJActionID::Player1Jump, GJActionID::ToggleHitboxTrailOnDeath) ||
        inRange(GJActionID::Undo, GJActionID::ObjectOptions);
}

KeybindCategory categoryFor(GJKeybindManager* manager, int action) {
    switch (static_cast<GJActionGroup>(manager->groupForAction(action))) {
        case GJActionGroup::Gameplay: return KeybindCategory::Gameplay;
        case GJActionGroup::Editor: return KeybindCategory::Editor;
        default: return KeybindCategory::Universal;
    }
}

std::set<int> nativeActions(GJKeybindManager const* manager) {
    std::set<int> actions;
#ifdef GEODE_IS_WINDOWS
    int count = 0;
    if (auto table = KeybindingsLayer::getActionTable(count); table && count > 0) {
        // GD 2.2091 stores {actionId, menuTab} pairs. The SDK returns the
        // number of records through count, not the number of ints.
        for (int i = 0; i < count; ++i) actions.insert(table[2 * i]);
    }
#else
    // The action-table accessor is bound on Windows. On macOS use the SDK's
    // known action ranges, checked against the game's own name lookup below.
    auto addRange = [&](GJActionID first, GJActionID last) {
        for (auto id = static_cast<int>(first); id <= static_cast<int>(last); ++id) actions.insert(id);
    };
    addRange(GJActionID::MusicVolumeUp, GJActionID::SFXVolumeDown);
    addRange(GJActionID::Player1Jump, GJActionID::ToggleHitboxTrailOnDeath);
    addRange(GJActionID::Undo, GJActionID::ObjectOptions);
#endif
    for (auto const& [action, chords] : manager->m_actionToChords) actions.insert(action);
    if (manager->m_movementOverrideActive) {
        for (auto const& [action, chords] : manager->m_savedMovementBinds) actions.insert(action);
        for (auto const& [action, chords] : manager->m_displacedBinds) actions.insert(action);
    }
    return actions;
}

std::vector<int> configuredChords(GJKeybindManager* manager, int action) {
    if (manager->m_movementOverrideActive) {
        auto const& saved = manager->m_savedMovementBinds;
        if (auto it = saved.find(action); it != saved.end()) return {it->second.begin(), it->second.end()};
        if (GJKeybindManager::isMovementAction(action)) return {};
        auto current = manager->chordsForAction(action);
        auto const& displaced = manager->m_displacedBinds;
        if (auto it = displaced.find(action); it != displaced.end()) {
            current.insert(current.end(), it->second.begin(), it->second.end());
        }
        std::ranges::sort(current);
        current.erase(std::unique(current.begin(), current.end()), current.end());
        return current;
    }
    return manager->chordsForAction(action);
}
#endif

} // namespace

NativeBindingStatus nativeBindingStatus() {
#ifdef GEODE_IS_DESKTOP
    if (auto manager = GJKeybindManager::sharedState()) {
        return manager->m_movementOverrideActive ? NativeBindingStatus::LevelOverride : NativeBindingStatus::Global;
    }
#endif
    return NativeBindingStatus::Unavailable;
}

bool isNativeMenuFeature(int action) {
#ifdef GEODE_IS_DESKTOP
    // The native global audio actions are accessible menu features that also
    // work outside menus. Other Universal actions aren't inferred from scope.
    switch (static_cast<GJActionID>(action)) {
        case GJActionID::MusicVolumeUp: case GJActionID::MusicVolumeDown:
        case GJActionID::SFXVolumeUp: case GJActionID::SFXVolumeDown: return true;
        default: return false;
    }
#else
    return false;
#endif
}

void appendNativeBindings(std::vector<BindingEntry>& entries) {
#ifdef GEODE_IS_DESKTOP
    auto manager = GJKeybindManager::sharedState();
    if (!manager) return;
    auto editable = !manager->m_movementOverrideActive;
    for (auto action : nativeActions(manager)) {
        if (!isRobTopAction(action)) continue;
        auto name = GJKeybindManager::actionToString(action);
        if (!name || !GJKeybindManager::isKnownAction(action)) continue;
        auto chords = configuredChords(manager, action);
        auto add = [&](std::optional<int> chord, size_t index) {
            entries.push_back({
                .modID = "robtop.geometry-dash",
                .owner = "Geometry Dash",
                .settingKey = std::to_string(action),
                .action = name,
                .category = categoryFor(manager, action),
                .keybind = chord ? Keybind::fromVanillaChord(*chord) : Keybind{},
                .index = index,
                .hasBinding = chord.has_value(),
                .native = NativeBinding{action, chord, editable},
            });
        };
        if (chords.empty()) add(std::nullopt, 0);
        for (size_t i = 0; i < chords.size(); ++i) add(chords[i], i);
    }
#endif
}

std::string nativeShortcut(int chord) {
    auto binding = Keybind::fromVanillaChord(chord);
    if (isControllerKey(binding.key)) return inputBindingName(binding);
#ifdef GEODE_IS_DESKTOP
    return GJKeybindManager::chordToString(chord);
#else
    return binding.toString();
#endif
}

std::optional<int> nativeChordFor(Keybind const& binding) {
    if (binding.key == KEY_Unknown || (binding.key >= MOUSE_4 && binding.key <= MOUSE_8)) return std::nullopt;
    auto chord = binding.toVanillaChord();
#ifdef GEODE_IS_DESKTOP
    // Stick-click codes are Geode extensions outside RobTop's controller range.
    if (chord && isControllerKey(binding.key) && !GJKeybindManager::isControllerChord(*chord)) return std::nullopt;
#endif
    return chord;
}

bool writeNativeBinding(NativeBinding const& entry, std::optional<Keybind> replacement, bool append) {
#ifdef GEODE_IS_DESKTOP
    auto manager = GJKeybindManager::sharedState();
    if (!manager || manager->m_movementOverrideActive || !isRobTopAction(entry.action) || !GJKeybindManager::isKnownAction(entry.action)) return false;
    auto current = manager->chordsForAction(entry.action);
    if (entry.chord && !std::ranges::contains(current, *entry.chord)) return false;
    if (!entry.chord && !append && !current.empty()) return false;
    if (!replacement) {
        if (!entry.chord) return false;
        manager->unbindChord(*entry.chord, entry.action);
        return true;
    }

    auto chord = nativeChordFor(*replacement);
    if (!chord) return false;
    if (!append && entry.chord == chord) return true;
    if (std::ranges::contains(current, *chord)) return false;

    // The native editor updates this same manager. GD serializes it through its normal save lifecycle.
    manager->bindChord(*chord, entry.action);
    if (!std::ranges::contains(manager->chordsForAction(entry.action), *chord)) return false;
    if (!append && entry.chord) manager->unbindChord(*entry.chord, entry.action);
    return true;
#else
    return false;
#endif
}

} // namespace ukq
