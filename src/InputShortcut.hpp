#pragma once

#include <optional>

#include <Geode/utils/Keyboard.hpp>

namespace ukq {

bool preferControllerInput();
bool preferredControllerPlayerTwo();
bool controllerOpeningShortcutEnabled();

class KeyboardNavigationWindowScope {
public:
    KeyboardNavigationWindowScope() = default;
    KeyboardNavigationWindowScope(KeyboardNavigationWindowScope const&) = delete;
    KeyboardNavigationWindowScope& operator=(KeyboardNavigationWindowScope const&) = delete;
    ~KeyboardNavigationWindowScope() { close(); }

    void open();
    void close();

private:
    bool m_open = false;
};

void installKeyboardInput();
void setCustomOpeningShortcut(std::optional<geode::Keybind> shortcut);

} // namespace ukq
