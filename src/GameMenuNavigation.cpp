#include "GameMenuNavigation.hpp"

#include <algorithm>
#include <utility>
#include <vector>

#include <Geode/Geode.hpp>
#include <Geode/binding/CCBlockLayer.hpp>
#include <Geode/binding/DialogLayer.hpp>
#include <Geode/binding/EditorUI.hpp>
#include <Geode/binding/FLAlertLayer.hpp>
#include <Geode/binding/GJBaseGameLayer.hpp>
#include <Geode/binding/GJDropDownLayer.hpp>
#include <Geode/binding/KeybindCapturePopup.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <Geode/cocos/CCScheduler.h>
#include <Geode/cocos/layers_scenes_transitions_nodes/CCTransition.h>
#include <Geode/cocos/robtop/keyboard_dispatcher/CCKeyboardDispatcher.h>
#include <Geode/cocos/robtop/mouse_dispatcher/CCMouseDispatcher.h>
#include <Geode/cocos/text_input_node/CCIMEDispatcher.h>
#include <Geode/cocos/touch_dispatcher/CCTouchHandler.h>
#include <Geode/loader/GameEvent.hpp>
#include <Geode/utils/Keyboard.hpp>
#include <Geode/utils/async.hpp>

#include "InputShortcut.hpp"
#include "InterfacePopup.hpp"
#include "KeyboardNavigationHint.hpp"

using namespace cocos2d;
using namespace geode::prelude;

namespace ukq {
namespace {

struct MenuScreen {
    CCNode* scope = nullptr;
    bool transitioning = false;
    EditorUI* editor = nullptr;
};

bool isMenuDialog(CCNode* node) {
    return typeinfo_cast<FLAlertLayer*>(node) || typeinfo_cast<GJDropDownLayer*>(node) ||
        typeinfo_cast<CCBlockLayer*>(node) || typeinfo_cast<DialogLayer*>(node);
}

bool isModalTouchLayer(CCNode* node, CCTargetedTouchHandler* handler) {
    if (!handler->isSwallowsTouches() || handler->getPriority() >= -100 || !typeinfo_cast<CCLayerColor*>(node)) {
        return false;
    }
    auto visible = CCDirector::get()->getWinSize();
    auto size = node->getContentSize();
    auto world = node->convertToWorldSpace(size) - node->convertToWorldSpace(CCPointZero);
    return world.x >= visible.width * .9f && world.y >= visible.height * .9f;
}

bool visibleInScene(CCNode* node, CCScene* scene) {
    for (; node; node = node->getParent()) {
        if (!node->isRunning() || !node->isVisible()) return false;
        if (node == scene) return true;
    }
    return false;
}

auto drawOrder(CCNode* node, CCScene* scene) {
    std::vector<std::pair<int, unsigned int>> order;
    for (; node && node != scene; node = node->getParent()) {
        order.emplace_back(node->getZOrder(), node->getOrderOfArrival());
    }
    std::ranges::reverse(order);
    return order;
}

CCNode* frontModal(CCScene* scene) {
    CCNode* top = nullptr;
    std::vector<std::pair<int, unsigned int>> topOrder;
    auto consider = [&](CCNode* node) {
        if (!visibleInScene(node, scene)) return;
        auto order = drawOrder(node, scene);
        if (!top || topOrder < order) {
            top = node;
            topOrder = std::move(order);
        }
    };
    // Some dialogs temporarily unregister touch while animating in.
    for (auto child : scene->getChildrenExt()) {
        if (isMenuDialog(child)) consider(child);
    }
    // The dispatcher covers mod popups and dialogs attached below the scene.
    auto handlers = CCDirector::get()->getTouchDispatcher()->m_pTargetedHandlers;
    for (auto handler : CCArrayExt<CCTargetedTouchHandler*>(handlers)) {
        auto node = typeinfo_cast<CCNode*>(handler->getDelegate());
        if (node && (isMenuDialog(node) || isModalTouchLayer(node, handler))) consider(node);
    }
    return top;
}

MenuScreen activeMenu() {
    auto scene = CCDirector::get()->getRunningScene();
    if (!scene) return {};
    if (typeinfo_cast<CCTransitionScene*>(scene)) return {.transitioning = true};
    if (auto modal = frontModal(scene)) {
        // macOS bindings lack linkable RTTI for the native keybind popup.
        if (CCKeyboardDispatcher::get()->getCaptureMode() || cocos::getObjectName(modal) == KeybindCapturePopup::CLASS_NAME ||
            typeinfo_cast<DialogLayer*>(modal)) {
            // These accept keyboard input themselves. Preserve the active
            // navigation mode for the menu they return to.
            return {.transitioning = true};
        }
        return {modal};
    }
    auto gameplay = GJBaseGameLayer::get();
    for (auto node = static_cast<CCNode*>(gameplay); node; node = node->getParent()) {
        if (node != scene) continue;
        auto editor = typeinfo_cast<LevelEditorLayer*>(gameplay);
        if (editor && editor->m_playbackMode == PlaybackMode::Not && visibleInScene(editor->m_editorUI, scene)) {
            return {.editor = editor->m_editorUI};
        }
        return {};
    }
    return {scene};
}

#ifdef GEODE_IS_DESKTOP
constexpr auto HINT_SETTING = "keyboard-navigation-hint";

CCNode* hintScope(MenuScreen const& screen, bool editing) {
    if (editing || bindingCaptureIsActive() || CCKeyboardDispatcher::get()->getCaptureMode()) return nullptr;
    if (screen.editor) return screen.editor;
    if (!screen.scope) return nullptr;

    // Some overlays can appear during a live level. Check the underlying game state.
    auto scene = CCDirector::get()->getRunningScene();
    auto gameplay = GJBaseGameLayer::get();
    for (auto node = static_cast<CCNode*>(gameplay); node; node = node->getParent()) {
        if (node != scene) continue;
        if (auto play = typeinfo_cast<PlayLayer*>(gameplay); play && (play->m_isPaused || play->m_hasCompletedLevel)) {
            return screen.scope;
        }
        if (auto editor = typeinfo_cast<LevelEditorLayer*>(gameplay); editor && editor->m_playbackMode == PlaybackMode::Not) {
            return screen.scope;
        }
        return nullptr;
    }
    return screen.scope;
}
#endif

class GameMenuNavigation final : public CCObject {
public:
#ifdef GEODE_IS_DESKTOP
    KeyboardNavigationHint hint;

    bool observeHintKey(enumKeyCodes key) {
        if (!hint.needsKey()) return false;
        auto screen = activeMenu();
        auto editing = CCIMEDispatcher::sharedDispatcher()->hasDelegate();
        return hint.onKey(hintScope(screen, editing), screen.editor != nullptr, key);
    }
#endif

    void updateMenu(float) {
        auto screen = activeMenu();
        auto editing = CCIMEDispatcher::sharedDispatcher()->hasDelegate();
#ifdef GEODE_IS_DESKTOP
        if (hint.needsUpdate()) hint.update(hintScope(screen, editing));
#endif
        auto ukq = screen.scope && ownsUKQKeyboardMenu(screen.scope);
        if (screen.scope && (!editing || ukq || m_focus.editingText())) m_window.open();
        else m_window.close();

        if (!m_enabled) return;
        if (!screen.scope) {
            m_focus.clear();
            m_scope = {};
            m_enabled = screen.transitioning;
            return;
        }
        if (m_scope.lock().data() != screen.scope) {
            m_focus.clear();
            m_scope = WeakRef<CCNode>(screen.scope);
            if (ukq) enableUKQKeyboardMenu();
        }
        if (!ukq && !editing && !m_focus.hasFocus()) m_focus.begin(screen.scope);
    }

    bool navigate(NavigationCommand command) {
        auto screen = activeMenu();
        if (!screen.scope) {
            updateMenu(0.f);
            return false;
        }
        if (ownsUKQKeyboardMenu(screen.scope)) return navigateUKQWithKeyboard(command);

        if (CCIMEDispatcher::sharedDispatcher()->hasDelegate()) {
            return command == NavigationCommand::ToggleKeyboard && m_enabled && m_focus.endTextEditing();
        }
        if (command == NavigationCommand::ToggleKeyboard) {
            if (m_enabled) {
                m_enabled = false;
                m_focus.clear();
                m_scope = {};
                return true;
            }
            m_enabled = m_focus.begin(screen.scope);
            if (m_enabled) m_scope = WeakRef<CCNode>(screen.scope);
            return m_enabled;
        }
        if (!m_enabled) return false;
        if (m_scope.lock().data() != screen.scope) {
            m_focus.clear();
            m_scope = WeakRef<CCNode>(screen.scope);
            return m_focus.begin(screen.scope);
        }
        auto keepScopeAlive = Ref(screen.scope);
        auto handled = m_focus.navigate(screen.scope, command);
        if (command == NavigationCommand::Confirm) updateMenu(0.f);
        return handled;
    }

    bool scroll(CCPoint direction) {
        if (bindingCaptureIsActive() || CCIMEDispatcher::sharedDispatcher()->hasDelegate() ||
            CCKeyboardDispatcher::get()->getCaptureMode()) return false;

        auto screen = activeMenu();
        constexpr float wheelStep = 12.f;
        auto y = -direction.y * wheelStep;
        auto x = -direction.x * wheelStep;
        if (screen.editor) return screen.editor->scrollWheel(y, x);
        if (!screen.scope) return false;

        auto keepScopeAlive = Ref(screen.scope);
        auto ukq = ownsUKQKeyboardMenu(screen.scope);
        if (ukq ? scrollUKQWithKeyboard(direction) : m_focus.scroll(screen.scope, direction)) return true;

        // Global wheel delegates may belong to a screen beneath a modal.
        if (screen.scope != CCDirector::get()->getRunningScene()) return false;
        if (ScrollWheelEvent().send(-direction.x, direction.y) == ListenerResult::Stop) return true;
        if (screen.scope != activeMenu().scope) return false;
        return CCMouseDispatcher::get()->dispatchScrollMSG(y, x);
    }

private:
    bool m_enabled = false;
    MenuFocus m_focus;
    WeakRef<CCNode> m_scope;
    KeyboardNavigationWindowScope m_window;
};

GameMenuNavigation* s_navigation = nullptr;

} // namespace

bool navigateGameMenuWithKeyboard(NavigationCommand command) {
    return s_navigation && s_navigation->navigate(command);
}

bool scrollGameMenuWithKeyboard(CCPoint direction) {
    return s_navigation && s_navigation->scroll(direction);
}

bool observeKeyboardNavigationHintKey(enumKeyCodes key) {
#ifdef GEODE_IS_DESKTOP
    return s_navigation && s_navigation->observeHintKey(key);
#else
    return false;
#endif
}

$on_game(Loaded) {
    s_navigation = new GameMenuNavigation;
#ifdef GEODE_IS_DESKTOP
    auto mod = Mod::get();
    s_navigation->hint.setEnabled(mod->getSettingValue<bool>(HINT_SETTING));
    listenForSettingChanges<bool>(HINT_SETTING, [](bool enabled) {
        if (s_navigation) s_navigation->hint.setEnabled(enabled);
    }, mod);

    auto path = mod->getSaveDir() / SETUP_FILE_NAME;
    async::spawn(
        [path = std::move(path)]() -> arc::Future<std::optional<SetupData>> { co_return readSetup(path); },
        [](std::optional<SetupData> data) {
            if (s_navigation && data) s_navigation->hint.setSavedLanguage(data->language);
        }
    );
#endif
    CCDirector::get()->getScheduler()->scheduleSelector(
        schedule_selector(GameMenuNavigation::updateMenu), s_navigation, .12f, false);
    s_navigation->updateMenu(0.f);
}

$on_game(Exiting) {
    if (auto navigation = std::exchange(s_navigation, nullptr)) {
#ifdef GEODE_IS_DESKTOP
        navigation->hint.dismiss();
#endif
        CCDirector::get()->getScheduler()->unscheduleSelector(
            schedule_selector(GameMenuNavigation::updateMenu), navigation);
        navigation->release();
    }
}

} // namespace ukq
