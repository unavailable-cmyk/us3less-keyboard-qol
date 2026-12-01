#include "BindingActions.hpp"

#include <algorithm>
#include <map>

#include <Geode/utils/string.hpp>

#include "NativeBindings.hpp"

namespace ukq {
namespace {

ActionCategory categoryFor(BindingEntry const& entry) {
    if (!entry.native) return ActionCategory::Mods;
    if (entry.category == geode::KeybindCategory::Editor) return ActionCategory::Editor;
    if (entry.category == geode::KeybindCategory::Gameplay) return ActionCategory::Level;
    if (isNativeMenuFeature(entry.native->action)) return ActionCategory::MenuFeatures;
    return ActionCategory::All;
}

} // namespace

ActionId actionId(BindingEntry const& entry) { return {entry.modID, entry.settingKey}; }

bool sameBindingSlot(BindingEntry const& a, BindingEntry const& b) {
    if (a.modID != b.modID || a.settingKey != b.settingKey) return false;
    if (a.native && b.native) return a.native->chord == b.native->chord;
    return !a.native && !b.native && a.index == b.index && a.keybind == b.keybind && a.hasBinding == b.hasBinding;
}

ActionCatalog loadActionCatalog() {
    ActionCatalog catalog;
    catalog.entries = allBindings();
    auto conflicts = conflictingBindings(catalog.entries);
    std::map<ActionId, size_t> positions;
    std::map<std::string, std::string> mods;
    for (size_t i = 0; i < catalog.entries.size(); ++i) {
        auto const& entry = catalog.entries[i];
        auto id = actionId(entry);
        auto [position, added] = positions.try_emplace(id, catalog.actions.size());
        if (added) {
            auto category = categoryFor(entry);
            catalog.actions.push_back({std::move(id), category, i});
            if (category == ActionCategory::Mods) mods.try_emplace(entry.modID, entry.owner);
        }
        auto& action = catalog.actions[position->second];
        if (!entry.hasBinding) continue;
        action.bindings.push_back(i);
        if (!action.shortcuts.empty()) action.shortcuts += "  ·  ";
        action.shortcuts += bindingShortcut(entry);
        if (std::ranges::contains(conflicts, &entry)) ++action.conflictingChords;
    }

    for (auto& action : catalog.actions) {
        auto const& entry = catalog.entries[action.representative];
        action.searchText = geode::utils::string::toLower(entry.action + " " + entry.owner + " " + action.shortcuts);
    }
    std::ranges::sort(catalog.actions, [&](auto const& a, auto const& b) {
        auto order = geode::utils::string::caseInsensitiveCompare(
            catalog.entries[a.representative].action, catalog.entries[b.representative].action);
        return order != 0 ? order < 0 : a.id < b.id;
    });
    catalog.mods.assign(mods.begin(), mods.end());
    std::ranges::sort(catalog.mods, [](auto const& a, auto const& b) {
        auto order = geode::utils::string::caseInsensitiveCompare(a.second, b.second);
        return order != 0 ? order < 0 : a.first < b.first;
    });
    return catalog;
}

} // namespace ukq
