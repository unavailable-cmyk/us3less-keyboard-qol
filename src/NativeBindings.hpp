#pragma once

#include "KeybindRegistry.hpp"

namespace ukq {

enum class NativeBindingStatus { Unavailable, Global, LevelOverride };

NativeBindingStatus nativeBindingStatus();
bool isNativeMenuFeature(int action);
void appendNativeBindings(std::vector<BindingEntry>& entries);
std::string nativeShortcut(int chord);
std::optional<int> nativeChordFor(geode::Keybind const& binding);
bool writeNativeBinding(NativeBinding const& entry, std::optional<geode::Keybind> replacement, bool append = false);

} // namespace ukq
