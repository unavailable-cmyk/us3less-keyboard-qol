#pragma once

#include <string_view>
#include <vector>

#include <Geode/utils/Keyboard.hpp>

#include "SetupData.hpp"

namespace ukq {

enum class KeyCluster { Main, Navigation, Numpad };

struct KeyboardKey {
    std::string_view legend;
    float width = 1.f;
    cocos2d::enumKeyCodes code = cocos2d::KEY_None;
    KeyCluster cluster = KeyCluster::Main;
    float gapBefore = 0.f;
    unsigned int heightRows = 1;
    cocos2d::enumKeyCodes physicalCode = cocos2d::KEY_None;
};

struct KeyboardLayout {
    KeyboardType type;
    std::vector<std::vector<KeyboardKey>> rows;
};

KeyboardLayout const& keyboardLayout(KeyboardType type);
std::string_view keyboardName(Language language, KeyboardType type);
std::string_view keyboardKeyName(KeyboardLayout const& layout, size_t index, Language language);
cocos2d::enumKeyCodes keyboardKeyCode(KeyboardLayout const& layout, size_t index);
cocos2d::enumKeyCodes keyboardPhysicalKeyCode(KeyboardLayout const& layout, size_t index);

} // namespace ukq
