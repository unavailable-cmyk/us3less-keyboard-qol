#include "KeyboardInputState.hpp"

#ifdef GEODE_IS_WINDOWS
#include <array>
#include <Windows.h>
#endif

using namespace cocos2d;
using namespace geode;

namespace ukq {
namespace {

uint8_t modifierForKey(enumKeyCodes key) {
    switch (key) {
        case KEY_Shift: case KEY_LeftShift: case KEY_RightShift: return KeyboardModifier::Shift;
        case KEY_Control: case KEY_LeftControl: case KEY_RightControl: return KeyboardModifier::Control;
        case KEY_Alt: case KEY_LeftMenu: case KEY_RightMenu: return KeyboardModifier::Alt;
        case KEY_LeftWindowsKey: case KEY_RightWindowsKey: return KeyboardModifier::Super;
        default: return KeyboardModifier::None;
    }
}

#ifdef GEODE_IS_WINDOWS
constexpr uint64_t SYNTHETIC_ALTGR_CTRL_SCAN = 0x21d;

bool hasAltGrMapping(HKL layout) {
    // Probe the active layout without committing dead keys or changing its input state.
    constexpr UINT preserveKeyboardState = 1 << 2;
    constexpr BYTE down = 0x80;
    for (bool shifted : {false, true}) {
        std::array<BYTE, 256> state{};
        state[VK_CONTROL] = state[VK_LCONTROL] = down;
        state[VK_MENU] = state[VK_RMENU] = down;
        if (shifted) state[VK_SHIFT] = down;
        for (UINT key = VK_SPACE; key <= VK_OEM_102; ++key) {
            auto scanCode = MapVirtualKeyExW(key, MAPVK_VK_TO_VSC, layout);
            if (!scanCode) continue;
            WCHAR translated[8]{};
            auto count = ToUnicodeEx(key, scanCode, state.data(), translated, 8, preserveKeyboardState, layout);
            if (count < 0) return true;
            if (count > 0 && translated[0] > L' ' && translated[0] != 0x7f) {
                auto mapping = VkKeyScanExW(translated[0], layout);
                if (mapping != -1 && (HIBYTE(mapping) & 6) == 6) return true;
            }
        }
    }
    return false;
}

bool activeLayoutUsesAltGr() {
    static HKL lastLayout = nullptr;
    static bool supported = false;
    auto layout = GetKeyboardLayout(0);
    if (layout != lastLayout) {
        lastLayout = layout;
        supported = layout && hasAltGrMapping(layout);
    }
    return supported;
}

enumKeyCodes windowsModifierKey(KeyboardInputData const& source) {
    switch (source.native.code) {
        case VK_LCONTROL: return KEY_LeftControl;
        case VK_RCONTROL: return KEY_RightControl;
        case VK_CONTROL: return source.key == KEY_RightControl ? KEY_RightControl : KEY_LeftControl;
        case VK_LMENU: return KEY_LeftMenu;
        case VK_RMENU: return KEY_RightMenu;
        case VK_MENU: return source.key == KEY_RightMenu ? KEY_RightMenu : KEY_LeftMenu;
        case VK_LSHIFT: return KEY_LeftShift;
        case VK_RSHIFT: return KEY_RightShift;
        case VK_SHIFT: return source.key == KEY_RightShift ? KEY_RightShift : KEY_LeftShift;
        default: return source.key;
    }
}

struct WindowsModifiers {
    bool leftCtrl = false;
    bool rightCtrl = false;
    bool leftAlt = false;
    bool rightAlt = false;
    bool leftShift = false;
    bool rightShift = false;
    bool rightAltUsesAltGr = false;
    bool syntheticAltGrCtrl = false;

    bool controlHeld() const { return leftCtrl || rightCtrl; }
    bool altGrHeld() const { return rightAlt && (rightAltUsesAltGr || syntheticAltGrCtrl) && !controlHeld(); }
};
#endif

} // namespace

KeyboardInputState trackKeyboardInput(KeyboardInputData const& source) {
    using Action = KeyboardInputData::Action;
    auto result = KeyboardInputState{source, source.modifiers, modifierForKey(source.key)};

#ifdef GEODE_IS_WINDOWS
    // Geode exposes sided virtual keys and scan codes from its raw Windows input path.
    // Classify only UKQ's copy. Leave native input unchanged for Windows, GD and other mods.
    if (source.native.code != 0) {
        static WindowsModifiers state;
        auto key = windowsModifierKey(source);
        auto down = source.action != Action::Release;
        if (key == KEY_LeftControl && source.native.extra == SYNTHETIC_ALTGR_CTRL_SCAN) {
            state.syntheticAltGrCtrl = down;
            result.synthetic = true;
            return result;
        }

        auto wasAltGr = state.altGrHeld();
        switch (key) {
            case KEY_LeftControl: state.leftCtrl = down; break;
            case KEY_RightControl: state.rightCtrl = down; break;
            case KEY_LeftMenu: state.leftAlt = down; break;
            case KEY_LeftShift: state.leftShift = down; break;
            case KEY_RightShift: state.rightShift = down; break;
            case KEY_RightMenu:
                if (down && !state.rightAlt) {
                    state.rightAltUsesAltGr = state.syntheticAltGrCtrl || activeLayoutUsesAltGr();
                }
                state.rightAlt = down;
                if (!down) state.syntheticAltGrCtrl = false;
                break;
            default: break;
        }

        result.altGrHeld = state.altGrHeld();
        result.event.key = key;
        result.altGr = result.altGrHeld || (key == KEY_RightMenu && !down && wasAltGr);
        result.changedModifier = result.altGr && key == KEY_RightMenu ? KeyboardModifier::None : modifierForKey(key);
        constexpr auto tracked = KeyboardModifier::Control | KeyboardModifier::Alt | KeyboardModifier::Shift;
        auto modifiers = source.modifiers.value & ~tracked;
        if (state.controlHeld()) modifiers |= KeyboardModifier::Control;
        if (state.leftAlt || (state.rightAlt && !result.altGrHeld)) modifiers |= KeyboardModifier::Alt;
        if (state.leftShift || state.rightShift) modifiers |= KeyboardModifier::Shift;
        result.event.modifiers = static_cast<uint8_t>(modifiers);
        result.held = result.event.modifiers;
        if (source.action == Action::Release && result.changedModifier == KeyboardModifier::Super) {
            result.held &= static_cast<uint8_t>(~KeyboardModifier::Super);
        }
        return result;
    }
#endif

    if (source.action == Action::Release) result.held &= static_cast<uint8_t>(~result.changedModifier);
    else result.held |= result.changedModifier;
    return result;
}

} // namespace ukq
