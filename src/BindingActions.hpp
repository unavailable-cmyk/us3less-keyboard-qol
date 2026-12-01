#pragma once

#include <utility>

#include "KeybindRegistry.hpp"

namespace ukq {

enum class ActionCategory { All, Editor, MenuFeatures, Level, Mods };
enum class ActionStatus { All, Unbound, Conflicting };
using ActionId = std::pair<std::string, std::string>;

struct BindingAction {
    ActionId id;
    ActionCategory category;
    size_t representative;
    std::vector<size_t> bindings;
    std::string shortcuts;
    std::string searchText;
    size_t conflictingChords = 0;
};

struct ActionCatalog {
    std::vector<BindingEntry> entries;
    std::vector<BindingAction> actions;
    // Store the id separately, since different enabled mods can use the same display name.
    std::vector<std::pair<std::string, std::string>> mods;
};

ActionCatalog loadActionCatalog();
ActionId actionId(BindingEntry const& entry);
bool sameBindingSlot(BindingEntry const& a, BindingEntry const& b);

} // namespace ukq
