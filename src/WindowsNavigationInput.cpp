#include "InputShortcut.hpp"

#ifdef GEODE_IS_WINDOWS
#include <atomic>
#include <utility>

#include <Windows.h>
#include <Geode/Geode.hpp>
#include <Geode/loader/GameEvent.hpp>

namespace ukq {
namespace {

HHOOK s_windowHook = nullptr;
std::atomic<HWND> s_gameWindow = nullptr;
std::atomic_uint s_openScopes = 0;
thread_local bool s_consumedTab = false;

bool keyDown(int key) { return (GetKeyState(key) & 0x8000) != 0; }

LRESULT CALLBACK navigationKeyboardProc(int code, WPARAM key, LPARAM flags) {
    if (code == HC_ACTION && key == VK_TAB) {
        constexpr ULONG_PTR previousState = 1ul << 30;
        constexpr ULONG_PTR released = 1ul << 31;
        auto bits = static_cast<ULONG_PTR>(flags);
        if (bits & released) {
            if (std::exchange(s_consumedTab, false)) return 1;
        } else if (bits & previousState) {
            if (s_consumedTab) return 1;
        } else {
            auto window = s_gameWindow.load();
            s_consumedTab = window && s_openScopes.load() != 0 && GetForegroundWindow() == window &&
                keyDown(VK_CONTROL) && !keyDown(VK_MENU) && !keyDown(VK_SHIFT) &&
                !keyDown(VK_LWIN) && !keyDown(VK_RWIN);
            if (s_consumedTab) return 1;
        }
    }
    return CallNextHookEx(nullptr, code, key, flags);
}

void removeWindowHook() {
    if (auto hook = std::exchange(s_windowHook, nullptr)) UnhookWindowsHookEx(hook);
    s_gameWindow.store(nullptr);
}

void installWindowHook() {
    // GD 2.2091 and Geode receive keyboard presses through a separate
    // raw-input window. Suppress only the legacy copy of Ctrl+Tab on the
    // game window's own thread. Geode still receives the physical shortcut.
    auto window = GetForegroundWindow();
    if (!window || (s_windowHook && window == s_gameWindow.load())) return;
    DWORD owner = 0;
    auto thread = GetWindowThreadProcessId(window, &owner);
    if (!thread || owner != GetCurrentProcessId()) return;
    auto rawWindow = FindWindowW(L"GD_RawInput", nullptr);
    DWORD rawOwner = 0;
    if (!rawWindow || !GetWindowThreadProcessId(rawWindow, &rawOwner) || rawOwner != owner) return;
    removeWindowHook();
    s_windowHook = SetWindowsHookExW(WH_KEYBOARD, navigationKeyboardProc, nullptr, thread);
    if (s_windowHook) s_gameWindow.store(window);
}

} // namespace

void KeyboardNavigationWindowScope::open() {
    if (!std::exchange(m_open, true)) ++s_openScopes;
    installWindowHook();
}

void KeyboardNavigationWindowScope::close() {
    if (std::exchange(m_open, false)) --s_openScopes;
}

$on_game(Exiting) {
    removeWindowHook();
}

} // namespace ukq

#else
namespace ukq {
void KeyboardNavigationWindowScope::open() {}
void KeyboardNavigationWindowScope::close() {}
} // namespace ukq
#endif
