#pragma once

#include <Geode/utils/Keyboard.hpp>

namespace ukq {

struct KeyboardInputState {
    geode::KeyboardInputData event;
    geode::KeyboardModifier held;
    uint8_t changedModifier;
    bool altGr = false;
    bool altGrHeld = false;
    bool synthetic = false;
};

KeyboardInputState trackKeyboardInput(geode::KeyboardInputData const& source);

} // namespace ukq
