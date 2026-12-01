#include "InterfacePopup.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <functional>
#include <limits>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <Geode/Geode.hpp>
#include <Geode/cocos/actions/CCActionEase.h>
#include <Geode/cocos/actions/CCActionInstant.h>
#include <Geode/cocos/actions/CCActionInterval.h>
#include <Geode/cocos/layers_scenes_transitions_nodes/CCLayer.h>
#include <Geode/cocos/label_nodes/CCLabelTTF.h>
#include <Geode/cocos/menu_nodes/CCMenu.h>
#include <Geode/cocos/menu_nodes/CCMenuItem.h>
#include <Geode/cocos/text_input_node/CCIMEDispatcher.h>
#include <Geode/cocos/touch_dispatcher/CCTouch.h>
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/utils/Keyboard.hpp>
#include <Geode/utils/async.hpp>

#include "ActionPicker.hpp"
#include "BindingRecorder.hpp"
#include "ControllerLayouts.hpp"
#include "ControllerNavigation.hpp"
#include "KeybindRegistry.hpp"
#include "InputShortcut.hpp"
#include "KeyboardInputState.hpp"
#include "KeyboardLayouts.hpp"
#include "NativeBindings.hpp"
#include "SetupPopup.hpp"
#include "Translations.hpp"
#include "UIComponents.hpp"
#include "UIStyle.hpp"

using namespace geode::prelude;
using namespace cocos2d;

namespace ukq {
namespace {

using namespace ui::style;

constexpr std::string_view INTERFACE_POPUP_ID = "us3lesscreator.useless-keyboard-qol/interface-popup";
constexpr std::string_view KEYBOARD_SETTING_KEY = "keyboard-type";
constexpr std::string_view KEYBOARD_SETTING_OVERRIDE_KEY = "keyboard-type-overridden";
constexpr ccColor3B TEXT_WARNING = {255, 199, 127};

bool s_entryRequestPending = false;
bool s_syncingKeyboardSetting = false;
std::atomic_uint64_t s_keyboardWriteGeneration = 0;
std::mutex s_keyboardWriteMutex;
class InterfacePopup;
InterfacePopup* s_activeInterface = nullptr;
void persistSetupData(SetupData data);
bool containsForeignPopup(CCNode* node, CCNode* allowedPopup, bool ignoreAllowedChildren = false);

enum class Page { Keyboard, Bindings, Settings };
enum class CaptureMode { Replace, Append };

std::optional<bool> controllerPlayerPreference() {
    auto value = Mod::get()->getSettingValue<std::string>("controller-player");
    if (value == "Player 1") return false;
    if (value == "Player 2") return true;
    return std::nullopt;
}

bool isModifierCode(enumKeyCodes key) {
    return ukq::isModifierKey(key);
}

enumKeyCodes normalizedKey(enumKeyCodes key) {
    switch (key) {
        case KEY_LeftControl: case KEY_RightControl: return KEY_Control;
        case KEY_LeftShift: case KEY_RightShift: return KEY_Shift;
        case KEY_LeftMenu: case KEY_RightMenu: return KEY_Alt;
        case KEY_RightWindowsKey: return KEY_LeftWindowsKey;
        default: return key;
    }
}

bool sameKey(enumKeyCodes a, enumKeyCodes b) {
    return normalizedKey(a) == normalizedKey(b);
}

float backgroundTint(Mod* mod) {
    switch (mod->getSavedValue<int64_t>("appearance-opacity", 1)) {
        case 0: return .55f;
        case 2: return 1.f;
        default: return .94f;
    }
}

void fitLabel(CCLabelTTF* label, float maxWidth) {
    if (!label) return;
    auto naturalWidth = label->getContentSize().width;
    if (naturalWidth > 0.f) label->setScale(std::min(1.f, std::max(1.f, maxWidth) / naturalWidth));
}

CCLabelTTF* addLabel(CCNode* parent, std::string_view id, std::string_view text, float size, ccColor3B color, CCPoint position, float maxWidth = 10000.f) {
    auto item = ui::label(text, size, color);
    if (!item) return nullptr;
    item->setID(std::string(id));
    fitLabel(item, maxWidth);
    item->setPosition(position);
    parent->addChild(item);
    return item;
}

std::string localizedContext(Language language, KeybindCategory category) {
    auto text = category == KeybindCategory::Gameplay ? Text::InterfaceContextGameplay :
        category == KeybindCategory::Editor ? Text::InterfaceContextEditor : Text::InterfaceContextUniversal;
    return std::string(translate(language, text));
}

class InterfacePopup final : public Popup {
public:
    static InterfacePopup* create(SetupData data, bool keyboardNavigation) {
        auto popup = new InterfacePopup();
        popup->m_keyboardNavigation = keyboardNavigation;
        if (popup->init(data)) {
            popup->autorelease();
            return popup;
        }
        delete popup;
        return nullptr;
    }

    ~InterfacePopup() override {
        if (s_activeInterface == this) {
            resetNavigationTriggers();
            s_activeInterface = nullptr;
        }
    }

    void onClose(CCObject* sender) override {
        if (m_closing) return;
        m_closing = true;
        resetNavigationTriggers();
        m_menuFocus.clear();
        closeCapture();
        finishActionPicker(false);
        this->setTouchEnabled(false);
        this->setKeypadEnabled(false);
        m_content->stopAllActions();
        m_content->setVisible(false);
        if (Mod::get()->getSavedValue<bool>("animations-enabled", true)) {
            this->stopAllActions();
            this->runAction(CCSequence::create(
                CCFadeTo::create(.14f, 0),
                CCCallFunc::create(this, callfunc_selector(InterfacePopup::finishClose)),
                nullptr
            ));
            return;
        }
        this->finishClose();
    }

    void keyBackClicked() override {
        if (m_picker) {
            finishActionPicker(false);
            return;
        }
        if (m_capture) {
            cancelCapture();
            return;
        }
        onClose(nullptr);
    }

    void setSetupData(SetupData data) {
        auto changed = data.keyboard != m_data.keyboard || data.language != m_data.language;
        if (data.keyboard != m_data.keyboard) {
            m_selectedKey.reset();
            m_selectedChord.reset();
        }
        m_data = data;
        if (changed) {
            m_message.clear();
            refreshAppearance();
            buildInterfaceContents();
        }
    }

    ListenerResult onKeyboardInput(KeyboardInputState const& input) {
        if (m_closing) return ListenerResult::Stop;
        if (input.synthetic) return ListenerResult::Stop;
        auto const& data = input.event;
        auto gamepad = isControllerKey(data.key);
        if (!gamepad) {
            m_heldModifiers = input.held.value;
            m_altGrHeld = input.altGrHeld;
        }
        if (data.action == KeyboardInputData::Action::Press) {
            m_pressedKeys.insert(data.key);
            if (!m_capture && !m_picker) {
                bool changeDevice = !m_manualInputView && m_controllerView != gamepad &&
                    data.key != KEY_Escape && (gamepad || !isModifierCode(data.key));
                auto player = gamepad ? controllerPlayerPreference().value_or(isSecondController(data.key)) : m_secondController;
                if (changeDevice || (m_controllerView && player != m_secondController)) {
                    m_secondController = player;
                    switchInputView(changeDevice ? gamepad : m_controllerView);
                }
            }
            refreshPressedKeyStates();
        } else if (data.action == KeyboardInputData::Action::Release) {
            m_pressedKeys.erase(data.key);
            refreshPressedKeyStates();
        }
        refreshKeySelectionText();
        if (m_picker) {
            if (data.action == KeyboardInputData::Action::Press && data.key == KEY_Escape) {
                finishActionPicker(false);
                return ListenerResult::Stop;
            }
            if (!gamepad && m_picker->searchHasFocus()) return ListenerResult::Propagate;
            return ListenerResult::Stop;
        }
        if (m_capture) {
            if (!gamepad && m_capture->keyboardNavigation && data.key != KEY_Escape) return ListenerResult::Stop;
            handleCaptureInput(input);
            return ListenerResult::Stop;
        }

        if (data.action == KeyboardInputData::Action::Press && data.key == KEY_Escape) {
            onClose(nullptr);
            return ListenerResult::Stop;
        }

        // The fullscreen interface is modal; do not let gameplay or other
        // mod actions fire while the user is interacting with the keyboard.
        return ListenerResult::Stop;
    }

    bool isCapturing() const { return m_capture.has_value(); }

    bool scrollWithKeyboard(CCPoint direction) {
        auto keepAlive = Ref(this);
        return !m_closing && isRunning() && !m_capture && m_menuFocus.scroll(menuFocusScope(), direction);
    }

    void enableKeyboardNavigation() {
        m_keyboardNavigation = true;
        refreshMenuFocus();
    }

    bool navigateKeyboard(NavigationCommand command) {
        if (m_closing || !isRunning() || (m_capture && !m_recorder)) return false;
        // A recorder opened with keyboard navigation off still accepts the navigation chord as a binding.
        if (m_recorder && !m_keyboardNavigation) return false;
        auto editingSearch = m_picker && m_picker->searchHasFocus();
        if (!editingSearch && CCIMEDispatcher::sharedDispatcher()->hasDelegate()) return false;
        auto keepAlive = Ref(this);
        auto& enabled = m_capture ? m_capture->keyboardNavigation : m_keyboardNavigation;
        if (command == NavigationCommand::ToggleKeyboard) {
            enabled = editingSearch || !enabled;
            if (editingSearch) m_picker->endSearchEditing();
            if (m_capture) {
                m_capture->pendingModifier.reset();
                refreshRecorder();
            }
            if (enabled) refreshMenuFocus();
            else m_menuFocus.clear();
            return true;
        }
        if (!enabled) return false;
        if (editingSearch) {
            if (command != NavigationCommand::Confirm) return false;
            m_picker->endSearchEditing();
            refreshMenuFocus();
            return true;
        }
        navigateFocusedControls(command);
        return true;
    }

    void updateControllerPlayer() {
        auto player = controllerPlayerPreference().value_or(preferredControllerPlayerTwo());
        if (player != m_secondController && m_controllerView) {
            m_selectedKey.reset();
            m_selectedChord.reset();
        }
        m_secondController = player;
        refreshKeybindList();
    }

    bool navigateController(NavigationCommand command) {
        if (m_closing || !isRunning()) return false;
        auto scene = CCDirector::get()->getRunningScene();
        if (!scene || containsForeignPopup(scene, this, true)) return false;
        auto keepAlive = Ref(this);
        if (m_capture && !m_recorder) return true;
        if (!m_manualInputView && !m_controllerView && !m_capture && !m_picker) {
            m_secondController = controllerPlayerPreference().value_or(preferredControllerPlayerTwo());
            switchInputView(true);
        }
        if (command == NavigationCommand::PreviousTab || command == NavigationCommand::NextTab) {
            if (!m_capture && !m_picker) {
                constexpr std::array pages{Page::Keyboard, Page::Bindings, Page::Settings};
                auto old = static_cast<size_t>(m_page);
                auto step = command == NavigationCommand::NextTab ? size_t{1} : pages.size() - 1;
                changePage(pages[(old + step) % pages.size()]);
                m_menuFocus.focus(m_content, m_content->getChildByIDRecursive(pageTabID(m_page)));
            }
            return true;
        }
        navigateFocusedControls(command);
        return true;
    }

    void refreshKeybindList() {
        if (m_closing || m_writingBinding) return;
        auto getScroll = [this] {
            return m_page == Page::Settings
                ? static_cast<ScrollLayer*>(m_content->getChildByID("ukq.interface.settings.scroll"))
                : activeBindingsScroll();
        };
        auto scroll = getScroll();
        auto offset = scroll ? scroll->getScrollFromTop() : 0.f;
        buildInterfaceContents();
        if (auto restored = getScroll()) restored->scrollToFromTop(offset);
        refreshRecorder();
        if (m_picker) m_picker->refreshCatalog();
        refreshMenuFocus();
    }

    void ccTouchEnded(CCTouch* touch, CCEvent* event) override {
        auto start = touch->getStartLocation();
        auto end = touch->getLocation();
        auto shouldDeselect = m_selectedKey && !m_closing && !m_recorder && !m_picker && ccpDistance(start, end) < 8.f &&
            outsideKeyboardAndSidebar(start) && outsideKeyboardAndSidebar(end);
        Popup::ccTouchEnded(touch, event);
        if (shouldDeselect && !m_closing) selectKey(std::nullopt);
    }

    void updateKeyHover(CCPoint point) {
        if (m_closing || m_recorder || m_picker || !m_keyboardMenu) return;
        auto local = m_keyboardMenu->convertToNodeSpace(point);
        CCMenuItemSprite* hovered = nullptr;
        for (auto const& [index, item] : m_keyButtons) {
            if (item->boundingBox().containsPoint(local)) {
                hovered = item;
                break;
            }
        }
        if (m_hoveredKey == hovered) return;
        if (m_hoveredKey) ui::setKeycapHovered(m_hoveredKey, false);
        m_hoveredKey = hovered;
        if (m_hoveredKey) ui::setKeycapHovered(m_hoveredKey, true);
    }

private:
    struct CaptureState {
        BindingEntry entry;
        CaptureMode mode = CaptureMode::Replace;
        std::optional<Keybind> pendingModifier;
        std::optional<enumKeyCodes> pendingTrigger;
        std::optional<Keybind> draft;
        bool openingShortcut = false;
        bool keyboardNavigation = false;
        bool sawAltGr = false;
        bool saveFailed = false;
    };

    SetupData m_data;
    CCNode* m_content = nullptr;
    CCNode* m_keyboard = nullptr;
    CCNode* m_sidebar = nullptr;
    Page m_page = Page::Keyboard;
    std::optional<size_t> m_selectedKey;
    std::optional<Keybind> m_selectedChord;
    bool m_controllerView = false;
    bool m_secondController = false;
    bool m_manualInputView = false;
    MenuFocus m_menuFocus;
    bool m_keyboardNavigation = false;
    CCRect m_keyboardBody;
    std::optional<CaptureState> m_capture;
    BindingRecorder* m_recorder = nullptr;
    ActionPicker* m_picker = nullptr;
    std::unordered_set<enumKeyCodes> m_pressedKeys;
    std::unordered_map<size_t, CCMenuItemSprite*> m_keyButtons;
    CCNode* m_keyboardMenu = nullptr;
    CCMenuItemSprite* m_hoveredKey = nullptr;
    std::string m_message;
    CCLabelTTF* m_keySelectionLabel = nullptr;
    uint8_t m_heldModifiers = KeyboardModifier::None;
    bool m_altGrHeld = false;
    float m_uiScale = 1.f;
    float m_keySelectionMaxWidth = 0.f;
    ccColor4F m_sectionEdge = SECTION_EDGE;
    bool m_closing = false;
    bool m_writingBinding = false;

    void finishClose() {
        if (s_activeInterface == this) s_activeInterface = nullptr;
        Popup::onClose(nullptr);
    }

    bool init(SetupData data) {
        m_controllerView = preferControllerInput();
        m_secondController = controllerPlayerPreference().value_or(preferredControllerPlayerTwo());
        auto visible = CCDirector::get()->getWinSize();
        auto width = std::max(1.f, visible.width);
        auto height = std::max(1.f, visible.height);
        if (!Popup::init(width, height, "square01_001.png")) return false;

        m_data = data;
        this->setID(std::string(INTERFACE_POPUP_ID));
        m_bgSprite->setVisible(false);
        m_closeBtn->setVisible(false);
        m_uiScale = std::min(width / 530.f, height / 420.f);

        this->setOpacity(255);
        refreshAppearance();

        m_content = CCNode::create();
        m_content->setID("ukq.interface.content");
        m_content->setAnchorPoint(CCPointZero);
        m_content->setContentSize({width, height});
        m_mainLayer->addChild(m_content, 2);
        buildInterfaceContents();

        ui::enter(m_content, CCPointZero, .25f);
        s_activeInterface = this;
        return true;
    }

    void refreshAppearance() {
        auto mod = Mod::get();
        auto tint = backgroundTint(mod);
        auto channel = [tint](GLubyte base, float blue) {
            return static_cast<GLubyte>(std::lround(std::lerp(static_cast<float>(base), blue * 255.f, tint)));
        };
        this->setColor(ccc3(channel(BACKDROP.r, PANEL.r), channel(BACKDROP.g, PANEL.g), channel(BACKDROP.b, PANEL.b)));

        m_sectionEdge = SECTION_EDGE;
        if (!mod->getSavedValue<bool>("appearance-glow", true)) m_sectionEdge.a *= .45f;
    }

    CCMenu* makeMenu(CCNode* parent, CCSize size, std::string_view id = "ukq.interface.menu") {
        auto menu = CCMenu::create();
        if (!menu) return nullptr;
        menu->setID(std::string(id));
        menu->setContentSize(size);
        menu->setAnchorPoint(CCPointZero);
        menu->setPosition(CCPointZero);
        parent->addChild(menu, 10);
        return menu;
    }

    ScrollLayer* makeScrollLayer(CCNode* parent, CCPoint origin, CCSize size, std::string_view id, int zOrder) {
        auto scroll = ScrollLayer::create(size);
        if (!scroll) return nullptr;
        // Lay out the viewport, its stencil, and its touch bounds from the same bottom-left origin.
        scroll->setAnchorPoint(CCPointZero);
        scroll->setPosition(origin);
        scroll->setID(std::string(id));
        scroll->enableTouchClipping(true);
        scroll->enableScrollClipping(true);
        parent->addChild(scroll, zOrder);
        return scroll;
    }

    ScrollLayer* activeBindingsScroll() const {
        auto panel = m_sidebar ? m_sidebar : m_content->getChildByID("ukq.interface.all-bindings");
        return panel ? typeinfo_cast<ScrollLayer*>(panel->getChildByID("ukq.interface.bindings.scroll")) : nullptr;
    }

    void addCloseControl(CCMenu* menu, CCSize size) {
        auto close = ui::button(translate(m_data.language, Text::Close), 65.f * m_uiScale, 29.f * m_uiScale,
            false, this, menu_selector(InterfacePopup::onCloseButton));
        if (!close) return;
        close->setID("ukq.interface.close");
        close->setPosition({size.width - 45.f * m_uiScale, size.height - 27.f * m_uiScale});
        menu->addChild(close, 20);
    }

    static std::string_view pageTabID(Page page) {
        return page == Page::Keyboard ? "ukq.interface.tab.keyboard" :
            page == Page::Bindings ? "ukq.interface.tab.bindings" : "ukq.interface.tab.settings";
    }

    CCNode* menuFocusScope() const {
        if (m_recorder) return m_recorder;
        if (m_picker) return m_picker;
        return m_content;
    }

    void refreshMenuFocus() {
        if (m_closing) return;
        auto scope = menuFocusScope();
        auto keyboardNavigation = m_capture ? m_capture->keyboardNavigation : m_keyboardNavigation;
        if (!keyboardNavigation) {
            m_menuFocus.refresh(scope);
            return;
        }
        CCNode* preferred = nullptr;
        if (m_recorder) preferred = m_recorder->getChildByIDRecursive("ukq.recorder.confirm");
        else if (!m_picker) preferred = m_content->getChildByIDRecursive(pageTabID(m_page));
        m_menuFocus.begin(scope, preferred);
    }

    void navigateFocusedControls(NavigationCommand command) {
        m_menuFocus.navigate(menuFocusScope(), command);
        if (command == NavigationCommand::Confirm) refreshMenuFocus();
    }

    void addPageTab(CCMenu* menu, Page page, std::string_view text, float x, float y, float width) {
        auto item = ui::button(text, width, 31.f * m_uiScale, page == m_page, this,
            menu_selector(InterfacePopup::onPageTab));
        if (!item) return;
        item->setID(std::string(pageTabID(page)));
        item->setTag(static_cast<int>(page));
        item->setPosition({x, y});
        menu->addChild(item);
    }

    void buildInterfaceContents() {
        if (!m_content) return;
        m_content->stopAllActions();
        m_content->setPosition(CCPointZero);
        m_content->setScale(1.f);
        m_content->removeAllChildrenWithCleanup(true);
        m_keyboard = nullptr;
        m_sidebar = nullptr;
        m_keySelectionLabel = nullptr;
        m_keyboardMenu = nullptr;
        m_hoveredKey = nullptr;
        m_keyButtons.clear();

        auto size = m_content->getContentSize();
        auto center = ccp(size.width * .5f, size.height * .5f);
        auto scale = m_uiScale;
        auto menu = makeMenu(m_content, size);
        addLabel(m_content, "ukq.interface.title", translate(m_data.language, Text::InterfaceTitle), 24.f * scale,
            TEXT_PRIMARY, {center.x, size.height - 25.f * scale}, size.width * .62f);
        auto modelName = m_controllerView ? controllerProfile(configuredControllerModel()).name : keyboardName(m_data.language, m_data.keyboard);
        addLabel(m_content, "ukq.interface.layout-name",
            m_capture && m_capture->openingShortcut ? translate(m_data.language, Text::InterfaceRecording) : modelName,
            13.f * scale, TEXT_SECONDARY, {center.x, size.height - 51.f * scale}, size.width * .5f);
        if (menu) {
            auto tabY = size.height - 86.f * scale;
            auto tabW = std::min(size.width * .164f, 134.f * scale);
            auto tabGap = 6.f * scale;
            auto tabStart = center.x - (tabW * 1.5f + tabGap);
            addPageTab(menu, Page::Keyboard, translate(m_data.language,
                m_controllerView ? Text::InterfaceTabController : Text::InterfaceTabKeyboard), tabStart + tabW * .5f, tabY, tabW);
            addPageTab(menu, Page::Bindings, translate(m_data.language, Text::InterfaceTabBindings), tabStart + tabW * 1.5f + tabGap, tabY, tabW);
            addPageTab(menu, Page::Settings, translate(m_data.language, Text::InterfaceTabSettings), tabStart + tabW * 2.5f + tabGap * 2.f, tabY, tabW);
            addCloseControl(menu, size);
            addInputViewControls(menu, size);
        }

        auto top = size.height - 110.f * scale;
        auto bottom = 22.f * scale;
        auto areaHeight = top - bottom;
        if (m_page == Page::Settings) buildSettingsPage(size, bottom, areaHeight);
        else if (m_page == Page::Bindings) buildBindingsPage(size, bottom, areaHeight);
        else buildKeyboardPage(size, bottom, areaHeight);

        if (m_capture && m_capture->openingShortcut) {
            auto hint = m_capture->sawAltGr ? Text::InterfaceAltGrHint : Text::InterfaceRecordingHint;
            addLabel(m_content, "ukq.interface.status", translate(m_data.language, hint), 9.f * scale,
                TEXT_WARNING, {center.x, 13.f * scale}, size.width * .72f);
        } else if (!m_message.empty()) {
            addLabel(m_content, "ukq.interface.status", m_message, 11.f * scale,
                TEXT_WARNING, {center.x, 13.f * scale}, size.width * .72f);
        }
        refreshMenuFocus();
    }

    void addInputViewControls(CCMenu* menu, CCSize size) {
        auto scale = m_uiScale;
        auto width = std::min(105.f * scale, size.width * .22f);
        auto y = size.height - 27.f * scale;
        auto text = m_controllerView ? Text::InterfaceTabKeyboard : Text::InterfaceTabController;
        auto button = ui::button(translate(m_data.language, text), width, 26.f * scale, false,
            this, menu_selector(InterfacePopup::onSwitchInputView));
        if (!button) return;
        button->setID("ukq.interface.input-view");
        button->setPosition({8.f * scale + width * .5f, y});
        menu->addChild(button);
        if (!m_controllerView || m_page != Page::Keyboard) return;
        auto player = ui::button(m_secondController ? "P2" : "P1", 30.f * scale, 22.f * scale, false,
            this, menu_selector(InterfacePopup::onSwitchControllerPlayer));
        if (!player) return;
        player->setID("ukq.interface.controller-player");
        player->setPosition({8.f * scale + width * .5f, y - 26.f * scale});
        menu->addChild(player);
    }

    void switchInputView(bool controller) {
        m_controllerView = controller;
        m_selectedKey.reset();
        m_selectedChord.reset();
        buildInterfaceContents();
    }

    void onSwitchInputView(CCObject*) {
        if (m_capture || m_picker) return;
        m_manualInputView = true;
        switchInputView(!m_controllerView);
    }

    void onSwitchControllerPlayer(CCObject*) {
        if (m_capture || m_picker) return;
        Mod::get()->setSettingValue<std::string>("controller-player", m_secondController ? "Player 1" : "Player 2");
    }

    bool stackSidebar() const {
        auto size = m_content->getContentSize();
        return size.width < size.height * 1.20f;
    }

    CCRect sidebarArea() const {
        auto body = m_keyboardBody;
        auto gap = 10.f * m_uiScale;
        if (stackSidebar()) {
            return {body.origin.x, body.origin.y, body.size.width, body.size.height * .57f - gap};
        }
        auto width = (body.size.width - gap) * .34f;
        return {body.getMaxX() - width, body.origin.y, width, body.size.height};
    }

    void positionKeyboard(float duration) {
        if (m_hoveredKey) {
            ui::setKeycapHovered(m_hoveredKey, false);
            m_hoveredKey = nullptr;
        }
        auto area = m_keyboardBody;
        if (m_selectedKey) {
            auto sidebar = sidebarArea();
            auto gap = 10.f * m_uiScale;
            if (stackSidebar()) {
                area.origin.y = sidebar.getMaxY() + gap;
                area.size.height = m_keyboardBody.getMaxY() - area.origin.y;
            } else {
                area.size.width = sidebar.getMinX() - gap - area.origin.x;
            }
        }

        auto captionHeight = 24.f * m_uiScale;
        ui::positionKeyboardModel(m_keyboard, {area.origin.x, area.origin.y + captionHeight,
            area.size.width, area.size.height - captionHeight}, duration);
        m_keySelectionMaxWidth = area.size.width - 12.f * m_uiScale;
        if (m_keySelectionLabel) {
            auto target = ccp(area.getMidX(), area.getMinY() + 9.f * m_uiScale);
            m_keySelectionLabel->stopAllActions();
            if (duration > 0.f) m_keySelectionLabel->runAction(CCEaseSineOut::create(CCMoveTo::create(duration, target)));
            else m_keySelectionLabel->setPosition(target);
        }
        refreshKeySelectionText();
    }

    void buildKeyboardPage(CCSize size, float bottom, float areaHeight) {
        auto margin = 10.f * m_uiScale;
        m_keyboardBody = CCRect{margin, bottom, size.width - margin * 2.f, areaHeight};
        auto all = allBindings();
        auto callback = menu_selector(InterfacePopup::onKeyboardKeySelected);
        auto markings = keyboardMarkings(all);
        if (m_controllerView) {
            m_keyboard = ui::interactiveController(configuredControllerModel(), m_secondController, m_selectedKey, this, callback, markings);
        } else {
            m_keyboard = ui::interactiveKeyboard(keyboardLayout(m_data.keyboard), m_data.language,
                m_keyboardBody.size.width, areaHeight - 24.f * m_uiScale, m_selectedKey, this, callback, markings);
        }
        m_keyboard->setID(m_controllerView ? "ukq.interface.controller-board" : "ukq.interface.keyboard-board");
        m_content->addChild(m_keyboard, 2);
        m_keyboardMenu = m_keyboard->getChildByIDRecursive(m_controllerView ? "ukq.interface.controller" : "ukq.interface.keyboard");
        if (m_keyboardMenu) {
            for (auto item : m_keyboardMenu->getChildrenExt<CCMenuItemSprite>()) {
                m_keyButtons.emplace(static_cast<size_t>(item->getTag()), item);
            }
        }
        refreshPressedKeyStates();
        m_keySelectionLabel = addLabel(m_content, "ukq.interface.key-selection", selectionStatus(),
            12.f * m_uiScale, TEXT_SECONDARY, CCPointZero);
        positionKeyboard(0.f);
        if (m_selectedKey) showSidebar(all, 0.f, true);
    }

    std::string selectionStatus() const {
        auto idx = m_selectedKey;
        auto text = idx
            ? std::string(translate(m_data.language, Text::SelectedKey)) + ": " +
                std::string(inputLegend(*idx))
            : std::string(translate(m_data.language, m_controllerView ? Text::ControllerSelectHint : Text::InterfacePlaceholder));
        if (m_controllerView) return text;
        std::string active;
        if (m_heldModifiers & KeyboardModifier::Control) active += "Ctrl";
        if (m_heldModifiers & KeyboardModifier::Alt) active += (active.empty() ? "" : " + ") + std::string("Alt");
        if (m_heldModifiers & KeyboardModifier::Shift) active += (active.empty() ? "" : " + ") + std::string("Shift");
        if (m_heldModifiers & KeyboardModifier::Super) active += (active.empty() ? "" : " + ") + std::string("Win");
        if (m_altGrHeld) active += (active.empty() ? "" : " + ") + std::string("AltGr");
        if (!active.empty()) text += "  ·  " + active;
        return text;
    }

    std::string_view inputLegend(size_t index) const {
        if (m_controllerView) return controllerLegend(configuredControllerModel(), static_cast<enumKeyCodes>(index));
        return keyboardKeyName(keyboardLayout(m_data.keyboard), index, m_data.language);
    }

    enumKeyCodes inputCode(size_t index) const {
        if (m_controllerView) return static_cast<enumKeyCodes>(index);
        return keyboardKeyCode(keyboardLayout(m_data.keyboard), index);
    }

    void refreshKeySelectionText() {
        if (!m_keySelectionLabel) return;
        m_keySelectionLabel->setString(selectionStatus().c_str());
        fitLabel(m_keySelectionLabel, m_keySelectionMaxWidth);
    }

    ui::KeyboardMarkings keyboardMarkings(std::vector<BindingEntry> const& bindings) const {
        ui::KeyboardMarkings markings;
        auto conflicts = conflictingBindings(bindings);
        if (m_controllerView) {
            for (auto const& entry : bindings) {
                if (!entry.hasBinding || !isControllerKey(entry.keybind.key)) continue;
                auto code = static_cast<size_t>(entry.keybind.key);
                markings.assigned.push_back(code);
                if (std::ranges::contains(conflicts, &entry)) markings.conflicts.push_back(code);
            }
            return markings;
        }
        auto const& layout = keyboardLayout(m_data.keyboard);
        size_t index = 0;
        for (auto const& row : layout.rows) {
            for (auto const& key : row) {
                if (key.code != KEY_None) {
                    if (std::ranges::any_of(bindings, [&](auto const& entry) { return bindingUsesKey(entry, key.code); })) {
                        markings.assigned.push_back(index);
                    }
                    if (std::ranges::any_of(conflicts, [&](auto entry) { return bindingUsesKey(*entry, key.code); })) {
                        markings.conflicts.push_back(index);
                    }
                }
                ++index;
            }
        }
        return markings;
    }

    bool outsideKeyboardAndSidebar(CCPoint point) const {
        auto contains = [point](CCNode* node) {
            if (!node) return false;
            return CCRect{CCPointZero, node->getContentSize()}.containsPoint(node->convertToNodeSpace(point));
        };
        auto model = m_keyboard ? m_keyboard->getChildByID(m_controllerView ? "ukq.controller.model" : "ukq.keyboard.model") : nullptr;
        return !contains(model) && !contains(m_sidebar);
    }

    CCPoint sidebarExit(CCRect area) const {
        return stackSidebar() ? ccp(area.origin.x, -area.size.height) : ccp(m_content->getContentWidth(), area.origin.y);
    }

    void showSidebar(std::vector<BindingEntry> const& all, float duration, bool opening) {
        auto area = sidebarArea();
        if (!m_sidebar) {
            m_sidebar = CCNode::create();
            m_sidebar->setID("ukq.interface.binding-sidebar");
            m_sidebar->setContentSize(area.size);
            m_sidebar->setPosition(duration > 0.f ? sidebarExit(area) : area.origin);
            m_content->addChild(m_sidebar, 5);
        }
        buildBindingList(m_sidebar, all, true);
        if (!opening) return;
        m_sidebar->stopAllActions();
        if (duration > 0.f) {
            m_sidebar->runAction(CCEaseSineOut::create(CCMoveTo::create(duration, area.origin)));
        } else {
            m_sidebar->setPosition(area.origin);
        }
    }

    void finishSidebarClose() {
        if (!m_sidebar || m_selectedKey) return;
        m_sidebar->removeFromParentAndCleanup(true);
        m_sidebar = nullptr;
    }

    void selectKey(std::optional<size_t> key) {
        if (key == m_selectedKey || !m_keyboard || m_recorder || m_picker) return;
        if (m_capture || !m_message.empty()) {
            m_capture.reset();
            m_message.clear();
            buildInterfaceContents();
        }
        auto previous = m_selectedKey;
        m_selectedKey = key;
        m_selectedChord.reset();
        if (key) {
            auto code = inputCode(*key);
            if (m_controllerView) m_selectedChord = Keybind{code, KeyboardModifier::None};
            else {
                auto physical = keyboardPhysicalKeyCode(keyboardLayout(m_data.keyboard), *key);
                m_selectedChord = Keybind{physical == KEY_None ? code : physical, m_heldModifiers};
            }
        }
        auto updateSelection = [this](std::optional<size_t> index, bool selected) {
            if (!index) return;
            auto item = m_keyButtons.find(*index);
            if (item != m_keyButtons.end()) ui::setKeycapSelected(item->second, selected);
        };
        updateSelection(previous, false);
        updateSelection(key, true);
        refreshPressedKeyStates();

        auto duration = Mod::get()->getSavedValue<bool>("animations-enabled", true) ? .20f : 0.f;
        if (key.has_value() != previous.has_value()) positionKeyboard(duration);
        else refreshKeySelectionText();

        if (key) {
            showSidebar(allBindings(), duration, !previous);
            return;
        }
        if (!m_sidebar) return;
        m_sidebar->stopAllActions();
        if (auto scroll = typeinfo_cast<ScrollLayer*>(m_sidebar->getChildByID("ukq.interface.bindings.scroll"))) {
            scroll->setTouchEnabled(false);
            scroll->enableScrollWheel(false);
        }
        if (duration <= 0.f) {
            finishSidebarClose();
            return;
        }
        m_sidebar->runAction(CCSequence::create(
            CCEaseSineOut::create(CCMoveTo::create(duration, sidebarExit(sidebarArea()))),
            CCCallFunc::create(this, callfunc_selector(InterfacePopup::finishSidebarClose)), nullptr));
    }

    void buildBindingsPage(CCSize size, float bottom, float height) {
        auto width = std::min(size.width - 20.f * m_uiScale, 800.f * m_uiScale);
        auto panel = CCNode::create();
        panel->setID("ukq.interface.all-bindings");
        panel->setContentSize({width, height});
        panel->setPosition({(size.width - width) * .5f, bottom});
        m_content->addChild(panel, 1);
        buildBindingList(panel, allBindings(), false);
    }

    void buildBindingList(CCNode* panel, std::vector<BindingEntry> const& all, bool sidebar) {
        panel->removeAllChildrenWithCleanup(true);
        auto scale = m_uiScale;
        auto [width, height] = panel->getContentSize();
        auto background = ui::roundedRect(width, height, SECTION_RADIUS * scale,
            SECTION, m_sectionEdge, ui::borderWidth(SECTION_STROKE));
        panel->addChild(background);

        auto language = m_data.language;
        auto heading = std::string(translate(language, sidebar ? Text::InterfaceBindingsTitle : Text::InterfaceTabBindings));
        if (sidebar) {
            heading += ": ";
            if (m_selectedChord && m_selectedChord->modifiers) heading += m_selectedChord->toString();
            else heading += inputLegend(*m_selectedKey);
            auto menu = makeMenu(panel, panel->getContentSize(), "ukq.interface.bindings.menu");
            auto close = ui::button(translate(language, Text::Close), 44.f * scale, 22.f * scale,
                false, this, menu_selector(InterfacePopup::onSidebarClose));
            if (menu && close) {
                close->setID("ukq.interface.bindings.close");
                close->setPosition({width - 29.f * scale, height - 18.f * scale});
                menu->addChild(close);
            }
            auto add = ui::button(translate(language, Text::PickerAddKeybind), width - 17.f * scale, 22.f * scale,
                true, this, menu_selector(InterfacePopup::onAddSelectedKeybind));
            if (menu && add) {
                add->setID("ukq.interface.bindings.add-keybind");
                add->setPosition({width * .5f, height - 43.f * scale});
                menu->addChild(add);
            }
        }
        auto headingWidth = width - (sidebar ? 60.f : 16.f) * scale;
        auto title = addLabel(panel, "ukq.interface.bindings.heading", heading, 13.f * scale, TEXT_PRIMARY,
            {sidebar ? 9.f * scale : width * .5f, height - 18.f * scale}, headingWidth);
        if (sidebar && title) title->setAnchorPoint({0.f, .5f});

        auto status = nativeBindingStatus();
        auto topInset = (sidebar ? 58.f : 35.f) * scale;
        if (status != NativeBindingStatus::Global) {
            auto text = status == NativeBindingStatus::Unavailable ? Text::InterfaceNativeUnavailable : Text::InterfaceNativeLevelOverride;
            addLabel(panel, "ukq.interface.bindings.native-notice", translate(language, text), 10.f * scale, TEXT_MUTED,
                {width * .5f, height - topInset - 2.f * scale}, width - 16.f * scale);
            topInset += 15.f * scale;
        }

        auto scrollW = width - 12.f * scale;
        auto scrollH = height - topInset - 7.f * scale;
        if (scrollH <= 0.f) return;
        auto scroll = makeScrollLayer(panel, {6.f * scale, 7.f * scale}, {scrollW, scrollH},
            "ukq.interface.bindings.scroll", 4);
        if (!scroll) return;
        if (m_picker) scroll->enableScrollWheel(false);

        std::vector<BindingEntry const*> bindings;
        auto code = sidebar ? inputCode(*m_selectedKey) : KEY_None;
        for (auto const& entry : all) {
            if (!sidebar || bindingUsesKey(entry, code)) bindings.push_back(&entry);
        }
        std::ranges::sort(bindings, [](auto a, auto b) {
            if (a->owner != b->owner) return a->owner < b->owner;
            if (a->action != b->action) return a->action < b->action;
            if (a->category != b->category) return a->category < b->category;
            return a->index < b->index;
        });

        std::vector<CCNode*> rows;
        auto rowGap = 4.f * scale;
        auto rowsHeight = 0.f;
        for (auto entry : bindings) {
            auto row = createBindingRow(*entry, scrollW - 4.f * scale, all, sidebar);
            rowsHeight += row->getContentHeight() + rowGap;
            rows.push_back(row);
        }
        auto contentHeight = std::max(scrollH, rowsHeight);
        scroll->m_contentLayer->setContentSize({scrollW, contentHeight});
        scroll->m_contentLayer->setAnchorPoint(CCPointZero);

        if (rows.empty()) {
            auto text = !sidebar ? Text::InterfaceNoActions : status == NativeBindingStatus::Unavailable
                ? Text::InterfaceBindingsEmptyMods : status == NativeBindingStatus::LevelOverride
                ? Text::InterfaceBindingsEmptyGlobal : Text::InterfaceBindingsEmpty;
            addLabel(scroll->m_contentLayer, "ukq.interface.bindings.empty", translate(language, text),
                11.f * scale, TEXT_MUTED, {scrollW * .5f, contentHeight - 16.f * scale}, scrollW - 8.f * scale);
        }
        auto y = contentHeight;
        for (auto row : rows) {
            auto h = row->getContentHeight();
            row->setPosition({scrollW * .5f, y - h * .5f});
            scroll->m_contentLayer->addChild(row);
            y -= h + rowGap;
        }
        scroll->scrollToTop();
    }

    CCNode* createBindingRow(BindingEntry const& entry, float width, std::vector<BindingEntry> const& all, bool sidebar) {
        auto scale = m_uiScale;
        auto language = m_data.language;
        auto editable = !entry.native || entry.native->editable;
        auto conflicts = conflictsFor(entry, all);
        auto note = entry.description;
        auto noteColor = TEXT_MUTED;
        if (!conflicts.empty()) {
            auto const& conflict = conflicts.front();
            note = std::string(translate(language, Text::InterfaceConflicts)) + ": " + conflict.owner + " · " + conflict.action;
            if (conflicts.size() > 1) note += " +" + std::to_string(conflicts.size() - 1);
            noteColor = TEXT_WARNING;
        } else if (entry.hasBinding && Mod::get()->getSavedValue<bool>("system-warnings", true) && isSystemShortcut(entry.keybind)) {
            note = translate(language, Text::InterfaceSystemWarning);
            noteColor = TEXT_WARNING;
        }

        auto height = ((editable ? 55.f : 37.f) + (note.empty() ? 0.f : 13.f)) * scale;
        auto row = CCNode::create();
        row->setID("ukq.interface.binding-row." + entry.modID + "." + entry.settingKey + "." + std::to_string(entry.index));
        row->setContentSize({width, height});
        row->setAnchorPoint({.5f, .5f});
        auto face = ui::roundedRect(width, height, ROW_RADIUS * scale, ROW, m_sectionEdge, ui::borderWidth(ROW_STROKE));
        face->setID("ukq.interface.binding-row.background");
        row->addChild(face);

        auto pad = 7.f * scale;
        auto inner = width - 2.f * pad;
        auto leftLabel = [&](std::string_view id, std::string_view text, float fontSize, ccColor3B color, float y, float room) {
            if (auto item = addLabel(row, id, text, fontSize * scale, color, {pad, y}, room)) {
                item->setAnchorPoint({0.f, .5f});
            }
        };
        leftLabel("ukq.interface.binding.action", entry.action, 12.f, TEXT_PRIMARY, height - 11.f * scale, inner);
        auto ownerContext = entry.owner + " · " + localizedContext(language, entry.category);
        leftLabel("ukq.interface.binding.owner", ownerContext, 9.f, TEXT_MUTED, height - 25.f * scale, inner * .58f);
        auto chord = entry.hasBinding ? bindingShortcut(entry) : std::string(translate(language, Text::InterfaceUnassigned));
        if (auto label = addLabel(row, "ukq.interface.binding.detail", chord, 11.f * scale,
            entry.hasBinding ? TEXT_PRIMARY : TEXT_MUTED, {width - pad, height - 25.f * scale}, inner * .38f)) {
            label->setAnchorPoint({1.f, .5f});
        }
        if (!note.empty()) leftLabel("ukq.interface.binding.note", note, 8.5f, noteColor, height - 39.f * scale, inner);
        if (!editable) return row;

        struct Control {
            Text caption;
            std::string_view id;
            std::function<void()> action;
        };
        std::vector<Control> controls;
        if (entry.hasBinding) controls.push_back({Text::InterfaceRebind, "rebind", [this, entry] { beginCapture(entry, CaptureMode::Replace); }});
        controls.push_back({Text::InterfaceAdd, "add", [this, entry] { beginCapture(entry, CaptureMode::Append); }});
        if (entry.hasBinding) controls.push_back({Text::InterfaceRemove, "remove", [this, entry] { removeEntry(entry); }});
        if (!entry.native) controls.push_back({Text::InterfaceReset, "reset", [this, entry] { resetEntry(entry); }});

        auto gap = 3.f * scale;
        auto controlW = std::min(88.f * scale, (inner - (controls.size() - 1) * gap) / controls.size());
        auto x = pad + controlW * .5f;
        for (auto& control : controls) {
            auto button = ui::actionButton(translate(language, control.caption), controlW, 19.f * scale, false,
                [this, sidebar, action = std::move(control.action)](Button*) {
                    if (!sidebar || m_selectedKey) action();
                });
            if (button) {
                button->setSwallowTouches(false);
                button->setID("ukq.interface.binding." + std::string(control.id));
                button->setPosition({x, 12.f * scale});
                row->addChild(button, 3);
            }
            x += controlW + gap;
        }
        return row;
    }

    void buildSettingsPage(CCSize size, float bottom, float areaHeight) {
        auto scale = m_uiScale;
        auto margin = 22.f * scale;
        auto gap = 14.f * scale;
        auto areaWidth = size.width - margin * 2.f;
        auto settingsWidth = areaWidth * .56f;
        auto previewX = margin + settingsWidth + gap;
        auto previewWidth = areaWidth - settingsWidth - gap;

        auto listPanel = ui::roundedRect(settingsWidth, areaHeight, SECTION_RADIUS * scale,
            SECTION, m_sectionEdge, ui::borderWidth(SECTION_STROKE));
        listPanel->setID("ukq.interface.settings.list-panel");
        listPanel->setPosition({margin, bottom});
        m_content->addChild(listPanel, 1);

        auto inset = 9.f * scale;
        auto replayHeight = 28.f * scale;
        auto replaySetup = ui::actionButton(translate(m_data.language, Text::ConfigReplaySetup), settingsWidth - 24.f * scale,
            replayHeight, true, [](Button*) {
                reopenSetupPopup(CCDirector::get()->getRunningScene());
            });
        if (replaySetup) {
            replaySetup->setID("ukq.interface.settings.restart-setup");
            replaySetup->setPosition({margin + settingsWidth * .5f, bottom + areaHeight - inset - replayHeight * .5f});
            m_content->addChild(replaySetup, 4);
        }

        auto scrollH = areaHeight - 2.f * inset - replayHeight - 8.f * scale;
        auto scroll = makeScrollLayer(m_content, {margin + 6.f * scale, bottom + inset},
            {settingsWidth - 12.f * scale, scrollH}, "ukq.interface.settings.scroll", 3);
        if (scroll) {
            auto rowH = 54.f * scale;
            auto rowGap = 6.f * scale;
            constexpr size_t settingCount = 9;
            auto contentH = std::max(scrollH, settingCount * (rowH + rowGap));
            scroll->m_contentLayer->setContentSize({settingsWidth - 12.f * scale, contentH});
            scroll->m_contentLayer->setAnchorPoint(CCPointZero);

            size_t index = 0;
            auto makeRow = [&](Text title, std::string value, std::function<void()> callback, std::string_view id) {
                auto rowW = settingsWidth - 26.f * scale;
                auto row = CCNode::create();
                row->setID(std::string(id));
                row->setContentSize({rowW, rowH});
                row->setAnchorPoint(ccp(.5f, .5f));
                auto face = ui::roundedRect(rowW, rowH, ROW_RADIUS * scale,
                    ROW, m_sectionEdge, ui::borderWidth(ROW_STROKE));
                row->addChild(face);
                auto buttonW = std::max(100.f * scale, rowW * .37f);
                auto buttonH = 32.f * scale;
                addLabel(row, "ukq.interface.settings.label", translate(m_data.language, title), 11.f * scale,
                    TEXT_PRIMARY, {10.f * scale + (rowW - buttonW - 20.f * scale) * .5f, rowH * .5f}, rowW - buttonW - 20.f * scale);
                auto button = ui::actionButton(value, buttonW, buttonH, true,
                    [callback = std::move(callback)](Button*) { callback(); });
                if (button) {
                    button->setSwallowTouches(false);
                    button->setID("ukq.interface.settings.value");
                    button->setPosition({rowW - buttonW * .5f - 9.f * scale, rowH * .5f});
                    row->addChild(button, 2);
                }
                auto y = contentH - rowH * .5f - index++ * (rowH + rowGap);
                row->setPosition({(settingsWidth - 12.f * scale) * .5f, y});
                scroll->m_contentLayer->addChild(row);
            };

            auto state = [this](bool enabled) {
                return std::string(translate(m_data.language, enabled ? Text::ConfigOn : Text::ConfigOff));
            };
            if (m_controllerView) {
                auto model = configuredControllerModel();
                makeRow(Text::ConfigControllerModel, std::string(controllerProfile(model).name), [model] {
                    auto next = controllerProfile(nextControllerModel(model)).name;
                    Mod::get()->setSettingValue<std::string>("controller-model", std::string(next));
                }, "ukq.interface.settings.controller-model");

                auto preference = controllerPlayerPreference();
                auto player = std::string(m_secondController ? "P2" : "P1");
                if (!preference) player = std::string(translate(m_data.language, Text::ConfigAutomatic)) + " · " + player;
                makeRow(Text::ConfigControllerPlayer, player, [preference] {
                    auto next = !preference ? "Player 1" : *preference ? "Auto" : "Player 2";
                    Mod::get()->setSettingValue<std::string>("controller-player", next);
                }, "ukq.interface.settings.controller-player");

                auto shortcut = controllerOpeningShortcutEnabled();
                makeRow(Text::ConfigControllerShortcut, state(shortcut), [shortcut] {
                    Mod::get()->setSettingValue<bool>("controller-open-shortcut", !shortcut);
                }, "ukq.interface.settings.controller-shortcut");

                auto navigation = Mod::get()->getSettingValue<bool>(CONTROLLER_NAVIGATION_SETTING);
                makeRow(Text::ConfigTriggerNavigation, state(navigation), [navigation] {
                    Mod::get()->setSettingValue<bool>(CONTROLLER_NAVIGATION_SETTING, !navigation);
                }, "ukq.interface.settings.controller-trigger-navigation");
            } else {
                constexpr std::array keyboards = {KeyboardType::Percent60, KeyboardType::Percent65, KeyboardType::Percent75, KeyboardType::Tenkeyless, KeyboardType::FullSize};
                auto keyboardIndex = static_cast<size_t>(m_data.keyboard);
                makeRow(Text::ConfigKeyboard, std::string(keyboardName(m_data.language, m_data.keyboard)), [this, keyboards, keyboardIndex] {
                    updateKeyboard(keyboards[(keyboardIndex + 1) % keyboards.size()]);
                }, "ukq.interface.settings.keyboard");

                makeRow(Text::ConfigShortcut, openingShortcutText(), [this] {
                    beginShortcutCapture();
                }, "ukq.interface.settings.shortcut");

                auto shortcut = Mod::get()->getSavedValue<bool>("opening-shortcut-enabled", true);
                makeRow(Text::ConfigShortcutToggle, state(shortcut), [this, shortcut] {
                    Mod::get()->setSavedValue<bool>("opening-shortcut-enabled", !shortcut);
                    refreshKeybindList();
                }, "ukq.interface.settings.shortcut-enabled");

                makeRow(Text::ConfigResetShortcut, std::string(translate(m_data.language, Text::ConfigResetShortcutAction)), [this] {
                    Mod::get()->setSavedValue<bool>("opening-shortcut-custom", false);
                    Mod::get()->setSavedValue<std::string>("opening-shortcut-key", "");
                    setCustomOpeningShortcut(std::nullopt);
                    refreshKeybindList();
                }, "ukq.interface.settings.shortcut-reset");
            }

            constexpr std::array languages = {Language::English, Language::BrazilianPortuguese, Language::Spanish};
            auto languageIndex = static_cast<size_t>(m_data.language);
            auto languageLabel = std::array{
                std::string(translate(m_data.language, Text::LanguageEnglish)),
                std::string(translate(m_data.language, Text::LanguagePortuguese)),
                std::string(translate(m_data.language, Text::LanguageSpanish))
            }[languageIndex];
            makeRow(Text::ConfigLanguage, languageLabel, [this, languages, languageIndex] {
                updateLanguage(languages[(languageIndex + 1) % languages.size()]);
            }, "ukq.interface.settings.language");

            auto animations = Mod::get()->getSavedValue<bool>("animations-enabled", true);
            makeRow(Text::ConfigAnimations, state(animations), [this, animations] {
                Mod::get()->setSavedValue<bool>("animations-enabled", !animations);
                refreshKeybindList();
            }, "ukq.interface.settings.animations");

            auto outline = Mod::get()->getSavedValue<bool>("appearance-glow", true);
            makeRow(Text::ConfigOutline, state(outline), [this, outline] {
                Mod::get()->setSavedValue<bool>("appearance-glow", !outline);
                refreshAppearance();
                refreshKeybindList();
            }, "ukq.interface.settings.glow");

            auto opacity = Mod::get()->getSavedValue<int64_t>("appearance-opacity", 1);
            auto opacityText = opacity == 0 ? Text::ConfigLow : opacity == 2 ? Text::ConfigHigh : Text::ConfigMedium;
            makeRow(Text::ConfigBackgroundTint, std::string(translate(m_data.language, opacityText)), [this, opacity] {
                Mod::get()->setSavedValue<int64_t>("appearance-opacity", (opacity + 1) % 3);
                refreshAppearance();
                refreshKeybindList();
            }, "ukq.interface.settings.opacity");

            auto warnings = Mod::get()->getSavedValue<bool>("system-warnings", true);
            makeRow(Text::ConfigWarnings, state(warnings), [this, warnings] {
                Mod::get()->setSavedValue<bool>("system-warnings", !warnings);
                refreshKeybindList();
            }, "ukq.interface.settings.warnings");

            scroll->scrollToTop();
        }

        auto previewPanel = ui::roundedRect(previewWidth, areaHeight, SECTION_RADIUS * scale,
            SECTION, m_sectionEdge, ui::borderWidth(SECTION_STROKE));
        previewPanel->setID("ukq.interface.settings.preview-panel");
        previewPanel->setPosition({previewX, bottom});
        m_content->addChild(previewPanel, 1);
        auto controller = configuredControllerModel();
        auto previewName = m_controllerView ? controllerProfile(controller).name : keyboardName(m_data.language, m_data.keyboard);
        addLabel(previewPanel, "ukq.interface.settings.keyboard-title", previewName,
            14.f * scale, TEXT_PRIMARY, {previewWidth * .5f, areaHeight - 28.f * scale}, previewWidth - 24.f * scale);
        CCNode* preview;
        if (m_controllerView) {
            preview = ui::interactiveController(controller, m_secondController, std::nullopt, nullptr, nullptr, {});
            ui::positionKeyboardModel(preview, {previewX + 12.f * scale, bottom + areaHeight * .23f,
                previewWidth - 24.f * scale, areaHeight * .56f});
            preview->setID("ukq.interface.settings.controller-preview");
        } else {
            preview = ui::keyboardPreview(keyboardLayout(m_data.keyboard), m_data.language, previewWidth - 24.f * scale, areaHeight * .56f);
            preview->setAnchorPoint(ccp(.5f, .5f));
            preview->setPosition({previewX + previewWidth * .5f, bottom + areaHeight * .51f});
            preview->setID("ukq.interface.settings.keyboard-preview");
        }
        m_content->addChild(preview, 2);
        auto hintText = m_controllerView ? Text::ControllerNavigationHint : Text::ConfigKeyboardPreviewHint;
        auto showHint = !m_controllerView || Mod::get()->getSettingValue<bool>(CONTROLLER_NAVIGATION_SETTING);
        auto hint = showHint ? ui::label(translate(m_data.language, hintText), 10.f * scale, TEXT_SECONDARY) : nullptr;
        if (hint) {
            hint->setID("ukq.interface.settings.preview-hint");
            fitLabel(hint, previewWidth - 24.f * scale);
            hint->setPosition({previewX + previewWidth * .5f, bottom + 28.f * scale});
            m_content->addChild(hint, 2);
        }
    }

    void refreshPressedKeyStates() {
        auto const& layout = keyboardLayout(m_data.keyboard);
        for (auto const& [index, item] : m_keyButtons) {
            if (m_controllerView) {
                if (m_pressedKeys.contains(static_cast<enumKeyCodes>(index))) item->selected();
                else item->unselected();
                continue;
            }
            auto code = keyboardKeyCode(layout, index);
            auto physicalCode = keyboardPhysicalKeyCode(layout, index);
            auto pressed = physicalCode == KEY_None
                ? std::ranges::any_of(m_pressedKeys, [code](auto key) { return sameKey(key, code); })
                : m_pressedKeys.contains(physicalCode) || m_pressedKeys.contains(code);
            if (pressed) item->selected();
            else item->unselected();
        }
    }

    void onKeyboardKeySelected(CCObject* sender) {
        auto index = static_cast<size_t>(static_cast<CCNode*>(sender)->getTag());
        if (inputCode(index) == KEY_None) return;
        selectKey(m_selectedKey == index ? std::nullopt : std::optional{index});
    }

    void onPageTab(CCObject* sender) {
        changePage(static_cast<Page>(static_cast<CCNode*>(sender)->getTag()));
    }

    void changePage(Page page) {
        if (m_capture || m_picker) return;
        if (page == m_page) {
            selectKey(std::nullopt);
            return;
        }
        m_page = page;
        m_selectedKey.reset();
        m_selectedChord.reset();
        m_capture.reset();
        m_message.clear();
        buildInterfaceContents();
    }

    void onSidebarClose(CCObject*) { selectKey(std::nullopt); }

    void onCloseButton(CCObject*) { if (!m_recorder && !m_picker) onClose(nullptr); }

    void onAddSelectedKeybind(CCObject*) {
        if (!m_selectedChord || m_closing || m_capture || m_picker) return;
        auto picker = ActionPicker::create(m_data.language, *m_selectedChord,
            [this](BindingEntry const& entry, Keybind value, bool replace) {
                m_writingBinding = true;
                auto saved = replace ? replaceBinding(entry, value) : appendBinding(entry, value);
                m_writingBinding = false;
                return saved;
            }, [this](bool saved) { finishActionPicker(saved); });
        if (!picker) return;
        m_picker = picker;
        if (auto scroll = activeBindingsScroll()) scroll->enableScrollWheel(false);
        picker->m_scene = this;
        picker->show();
        refreshMenuFocus();
    }

    void finishActionPicker(bool saved) {
        auto picker = std::exchange(m_picker, nullptr);
        if (!picker) return;
        picker->dismiss();
        if (auto scroll = activeBindingsScroll()) scroll->enableScrollWheel(true);
        if (saved) {
            m_message.clear();
            refreshKeybindList();
        } else {
            refreshMenuFocus();
        }
    }

    void beginCapture(BindingEntry entry, CaptureMode mode) {
        if (m_capture || m_picker || m_closing) return;
        auto current = entry.hasBinding ? bindingShortcut(entry) : std::string(translate(m_data.language, Text::InterfaceUnassigned));
        auto heading = mode == CaptureMode::Append ? Text::InterfaceAdd : Text::InterfaceRebind;
        auto recorder = BindingRecorder::create(m_data.language, heading, entry.action, current,
            [this] { confirmBinding(); }, [this] { cancelCapture(); });
        if (!recorder) return;

        m_capture = CaptureState{.entry = std::move(entry), .mode = mode, .sawAltGr = m_altGrHeld};
        if (m_hoveredKey) {
            ui::setKeycapHovered(m_hoveredKey, false);
            m_hoveredKey = nullptr;
        }
        m_recorder = recorder;
        refreshRecorder();
        recorder->m_scene = this;
        recorder->show();
        refreshMenuFocus();
        m_message.clear();
    }

    void beginShortcutCapture() {
        if (m_capture || m_picker) return;
        m_capture = CaptureState{.openingShortcut = true, .sawAltGr = m_altGrHeld};
        m_message.clear();
        buildInterfaceContents();
    }

    void closeCapture() {
        m_capture.reset();
        if (auto recorder = std::exchange(m_recorder, nullptr)) recorder->dismiss();
        refreshMenuFocus();
    }

    void cancelCapture() {
        if (!m_capture) return;
        auto inlineShortcut = m_capture->openingShortcut;
        closeCapture();
        m_message.clear();
        if (inlineShortcut) buildInterfaceContents();
    }

    void captureControllerInput(KeyboardInputData const& data) {
        using Action = KeyboardInputData::Action;
        if (m_capture->openingShortcut) return;
        auto& pending = m_capture->pendingTrigger;
        if (isNavigationTrigger(data.key) && Mod::get()->getSettingValue<bool>(CONTROLLER_NAVIGATION_SETTING)) {
            if (data.action == Action::Release && pending == data.key) {
                recordChord(Keybind{data.key, KeyboardModifier::None});
            } else if (data.action == Action::Press) {
                // Wait for release so holding both triggers can operate Confirm and Cancel without changing the draft.
                if (!navigationTriggersHeld(data.key)) pending = data.key;
                else if (pending && isSecondController(*pending) == isSecondController(data.key)) pending.reset();
            }
            return;
        }
        if (data.action == Action::Press) recordChord(Keybind{data.key, KeyboardModifier::None});
    }

    void handleCaptureInput(KeyboardInputState const& input) {
        if (!m_capture) return;
        auto const& data = input.event;
        if (data.action == KeyboardInputData::Action::Press && data.key == KEY_Escape) {
            cancelCapture();
            return;
        }
        if (data.key == KEY_None || data.key == KEY_Unknown) return;
        if (isControllerKey(data.key)) {
            captureControllerInput(data);
            return;
        }

        // Geode's native binding format has no AltGr modifier. Keep recording
        // instead of silently saving a plain key or a Ctrl+Alt chord.
        auto releasingRecordedModifier = data.action == KeyboardInputData::Action::Release &&
            m_capture->pendingModifier && m_capture->pendingModifier->key == data.key;
        if (input.altGr && !releasingRecordedModifier) {
            if (data.action != KeyboardInputData::Action::Release) m_capture->pendingModifier.reset();
            auto changed = m_capture->sawAltGr != input.altGrHeld;
            m_capture->sawAltGr = input.altGrHeld;
            if (changed) {
                if (m_recorder) refreshRecorder();
                else buildInterfaceContents();
            }
            return;
        }

        if (data.action == KeyboardInputData::Action::Press && isModifierCode(data.key)) {
            m_capture->sawAltGr = false;
            m_capture->saveFailed = false;
            m_capture->pendingTrigger.reset();
            m_capture->pendingModifier = Keybind{data.key, data.modifiers};
            refreshRecorder();
            return;
        }

        if (data.action == KeyboardInputData::Action::Press && !isModifierCode(data.key)) {
            recordChord(Keybind{data.key, data.modifiers});
            return;
        }

        if (releasingRecordedModifier) recordChord(*m_capture->pendingModifier);
    }

    void recordChord(Keybind value) {
        if (!m_capture) return;
        if (!m_capture->openingShortcut) {
            auto repeatedDraft = m_capture->draft == value;
            m_capture->pendingModifier.reset();
            m_capture->pendingTrigger.reset();
            m_capture->draft = value;
            m_capture->sawAltGr = m_altGrHeld;
            m_capture->saveFailed = false;
            auto canConfirm = refreshRecorder();
            if (repeatedDraft && canConfirm) confirmBinding();
            return;
        }

        closeCapture();
        Mod::get()->setSavedValue<bool>("opening-shortcut-custom", true);
        Mod::get()->setSavedValue<std::string>("opening-shortcut-key", value.toString());
        setCustomOpeningShortcut(value);
        m_message = isSystemShortcut(value)
            ? std::string(translate(m_data.language, Text::InterfaceSystemWarning)) : std::string{};
        buildInterfaceContents();
    }

    bool refreshRecorder() {
        if (!m_recorder || !m_capture) return false;
        auto const& capture = *m_capture;
        auto language = m_data.language;
        auto preview = capture.pendingModifier ? capture.pendingModifier : capture.draft;
        auto hint = capture.sawAltGr ? Text::InterfaceAltGrHint : Text::RecorderHint;
        if (!capture.sawAltGr && m_keyboardNavigation) {
            hint = capture.keyboardNavigation ? Text::RecorderResumeCapture : Text::RecorderNavigate;
        }
        std::string chord;
        std::string conflictText;
        std::string_view warning;
        auto canConfirm = capture.draft && !capture.pendingModifier && !capture.sawAltGr;
        if (preview) {
            auto nativeChord = capture.entry.native ? nativeChordFor(*preview) : std::nullopt;
            chord = nativeChord ? nativeShortcut(*nativeChord) : inputBindingName(*preview);
            if (capture.entry.native && !nativeChord) {
                hint = Text::RecorderUnsupported;
                canConfirm = false;
            } else {
                auto proposed = capture.entry;
                proposed.hasBinding = true;
                proposed.keybind = nativeChord ? Keybind::fromVanillaChord(*nativeChord) : *preview;
                if (capture.mode == CaptureMode::Append) proposed.index = std::numeric_limits<size_t>::max();

                auto all = allBindings();
                auto sameAction = [&](BindingEntry const& entry) {
                    return entry.modID == proposed.modID && entry.settingKey == proposed.settingKey;
                };
                auto conflicts = conflictsFor(proposed, all);
                if (std::ranges::any_of(conflicts, sameAction)) {
                    hint = Text::RecorderDuplicate;
                    canConfirm = false;
                    std::erase_if(conflicts, sameAction);
                }
                if (!conflicts.empty()) {
                    auto const& first = conflicts.front();
                    conflictText = std::string(translate(language, Text::InterfaceConflicts)) + ": " + first.owner + " · " +
                        first.action + " (" + localizedContext(language, first.category) + ")";
                    if (conflicts.size() > 1) conflictText += " +" + std::to_string(conflicts.size() - 1);
                }
            }
            if (isSystemShortcut(*preview)) warning = translate(language, Text::InterfaceSystemWarning);
            else if (isControllerShortcut(preview->key) && controllerOpeningShortcutEnabled()) {
                warning = translate(language, Text::ControllerShortcutWarning);
            }
        }
        if (canConfirm && !capture.keyboardNavigation) hint = Text::RecorderRepeatToConfirm;
        if (capture.saveFailed) hint = Text::InterfaceBindingSaveFailed;
        if (capture.sawAltGr) hint = Text::InterfaceAltGrHint;
        m_recorder->updatePreview(chord, translate(language, hint), conflictText, warning, canConfirm);
        return canConfirm;
    }

    void confirmBinding() {
        if (!m_recorder || !m_capture || !m_capture->draft || m_capture->pendingModifier || m_capture->sawAltGr) return;
        auto const& capture = *m_capture;
        m_writingBinding = true;
        auto saved = capture.mode == CaptureMode::Replace
            ? replaceBinding(capture.entry, *capture.draft)
            : appendBinding(capture.entry, *capture.draft);
        m_writingBinding = false;
        if (!saved) {
            m_capture->saveFailed = true;
            refreshRecorder();
            return;
        }
        closeCapture();
        m_message.clear();
        refreshKeybindList();
    }

    std::string openingShortcutText() const {
        auto mod = Mod::get();
        if (!mod->getSavedValue<bool>("opening-shortcut-custom", false)) {
            return std::string(translate(m_data.language, Text::ConfigDefaultShortcut));
        }
        auto saved = mod->getSavedValue<std::string>("opening-shortcut-key", "");
        auto parsed = Keybind::fromString(saved);
        return parsed ? parsed.unwrap().toString() : std::string(translate(m_data.language, Text::ConfigDefaultShortcut));
    }

    void removeEntry(BindingEntry const& entry) {
        if (m_picker || m_recorder) return;
        if (!removeBinding(entry)) m_message = std::string(translate(m_data.language, Text::InterfaceBindingRemoveFailed));
        else m_message.clear();
        buildInterfaceContents();
    }

    void resetEntry(BindingEntry const& entry) {
        if (m_picker || m_recorder) return;
        if (!resetBinding(entry)) m_message = std::string(translate(m_data.language, Text::InterfaceBindingResetFailed));
        else m_message.clear();
        buildInterfaceContents();
    }

    void updateLanguage(Language language) {
        if (language == m_data.language) return;
        m_data.language = language;
        rememberSetup(m_data);
        persistSetupData(m_data);
        buildInterfaceContents();
    }

    void updateKeyboard(KeyboardType keyboard) {
        if (keyboard == m_data.keyboard) return;
        m_data.keyboard = keyboard;
        m_selectedKey.reset();
        m_selectedChord.reset();
        rememberSetup(m_data);
        syncKeyboardSettingFromSetup(keyboard);
        persistSetupData(m_data);
        buildInterfaceContents();
    }
};

bool containsForeignPopup(CCNode* node, CCNode* allowedPopup, bool ignoreAllowedChildren) {
    if (node == allowedPopup && ignoreAllowedChildren) return false;
    if (node != allowedPopup && typeinfo_cast<Popup*>(node)) return true;
    for (auto child : node->getChildrenExt()) {
        if (containsForeignPopup(child, allowedPopup, ignoreAllowedChildren)) return true;
    }
    return false;
}

void persistSetupData(SetupData data) {
    auto mod = Mod::get();
    if (!mod) return;
    auto path = mod->getSaveDir() / SETUP_FILE_NAME;
    auto generation = s_keyboardWriteGeneration.fetch_add(1, std::memory_order_relaxed) + 1;
    async::spawn(
        [path = std::move(path), data, generation]() -> arc::Future<bool> {
            std::scoped_lock lock(s_keyboardWriteMutex);
            if (generation != s_keyboardWriteGeneration.load(std::memory_order_relaxed)) co_return false;
            auto result = writeSetup(path, data);
            if (!result) {
                log::error("Unable to save UKQ setup settings: {}", result.unwrapErr());
                co_return false;
            }
            co_return true;
        },
        [generation, data](bool saved) {
            if (saved && generation == s_keyboardWriteGeneration.load(std::memory_order_relaxed)) rememberSetup(data);
        }
    );
}

void persistKeyboardSetting(KeyboardType keyboard) {
    auto mod = Mod::get();
    auto path = mod->getSaveDir() / SETUP_FILE_NAME;
    auto generation = s_keyboardWriteGeneration.fetch_add(1, std::memory_order_relaxed) + 1;
    async::spawn(
        [path = std::move(path), keyboard, generation]() -> arc::Future<std::optional<SetupData>> {
            std::scoped_lock lock(s_keyboardWriteMutex);
            if (generation != s_keyboardWriteGeneration.load(std::memory_order_relaxed)) co_return std::nullopt;
            auto data = readSetup(path);
            if (!data) co_return std::nullopt;
            data->keyboard = keyboard;
            if (generation != s_keyboardWriteGeneration.load(std::memory_order_relaxed)) co_return std::nullopt;
            auto result = writeSetup(path, *data);
            if (!result) {
                log::error("Unable to save keyboard type from UKQ settings: {}", result.unwrapErr());
                co_return std::nullopt;
            }
            co_return data;
        },
        [generation](std::optional<SetupData> data) {
            if (data && generation == s_keyboardWriteGeneration.load(std::memory_order_relaxed)) rememberSetup(data);
        }
    );
}

void restoreSetupKeyboardChoice() {
    auto mod = Mod::get();
    auto path = mod->getSaveDir() / SETUP_FILE_NAME;
    auto generation = s_keyboardWriteGeneration.fetch_add(1, std::memory_order_relaxed) + 1;
    async::spawn(
        [path = std::move(path), generation]() -> arc::Future<std::optional<SetupData>> {
            std::scoped_lock lock(s_keyboardWriteMutex);
            if (generation != s_keyboardWriteGeneration.load(std::memory_order_relaxed)) co_return std::nullopt;
            co_return readSetup(path);
        },
        [generation](std::optional<SetupData> data) {
            if (!data || generation != s_keyboardWriteGeneration.load(std::memory_order_relaxed)) return;
            rememberSetup(data);
            updateInterfacePopup(CCDirector::get()->getRunningScene(), *data);
        }
    );
}

} // namespace

void syncKeyboardSettingFromSetup(KeyboardType keyboard) {
    auto mod = Mod::get();
    if (!mod) return;
    s_syncingKeyboardSetting = true;
    mod->setSettingValue<std::string>(KEYBOARD_SETTING_KEY, std::string(keyboardSettingValue(keyboard)));
    s_syncingKeyboardSetting = false;
    mod->setSavedValue<bool>(KEYBOARD_SETTING_OVERRIDE_KEY, false);
}

void onKeyboardSettingChanged(std::string const& value) {
    if (s_syncingKeyboardSetting) return;
    auto mod = Mod::get();
    if (!mod) return;
    if (value == KEYBOARD_SETTING_DEFAULT) {
        mod->setSavedValue<bool>(KEYBOARD_SETTING_OVERRIDE_KEY, false);
        restoreSetupKeyboardChoice();
        return;
    }
    auto keyboard = keyboardFromSettingValue(value);
    if (!keyboard) return;
    mod->setSavedValue<bool>(KEYBOARD_SETTING_OVERRIDE_KEY, true);
    if (auto data = rememberedSetup()) {
        data->keyboard = *keyboard;
        rememberSetup(data);
        updateInterfacePopup(CCDirector::get()->getRunningScene(), *data);
    }
    persistKeyboardSetting(*keyboard);
}

void updateInterfacePopup(CCScene* scene, SetupData data) {
    if (!scene || CCDirector::get()->getRunningScene() != scene || !s_activeInterface) return;
    s_activeInterface->setSetupData(data);
}

void openInterfacePopup(CCScene* scene, SetupData data, bool keyboardNavigation) {
    if (!scene || CCDirector::get()->getRunningScene() != scene) return;
    if (auto existing = scene->getChildByIDRecursive(INTERFACE_POPUP_ID)) {
        auto popup = static_cast<InterfacePopup*>(existing);
        popup->setSetupData(data);
        if (keyboardNavigation) popup->enableKeyboardNavigation();
        return;
    }
    auto popup = InterfacePopup::create(data, keyboardNavigation);
    if (!popup) {
        log::error("Failed to create the UKQ keybind interface");
        return;
    }
    popup->show();
}

bool requestUKQInterface(CCScene* scene) {
    if (!scene || s_entryRequestPending || CCDirector::get()->getRunningScene() != scene) return false;
    if (closeSetupFromShortcut(scene)) return true;
    auto existing = scene->getChildByIDRecursive(INTERFACE_POPUP_ID);
    if (existing) {
        if (containsForeignPopup(scene, existing)) return false;
        static_cast<InterfacePopup*>(existing)->onClose(nullptr);
        return true;
    }
    if (containsForeignPopup(scene, nullptr)) return false;

    s_entryRequestPending = true;
    auto path = Mod::get()->getSaveDir() / SETUP_FILE_NAME;
    async::spawn(
        [path = std::move(path)]() -> arc::Future<std::optional<SetupData>> { co_return readSetup(path); },
        [scene = Ref(scene)](std::optional<SetupData> saved) mutable {
            s_entryRequestPending = false;
            if (CCDirector::get()->getRunningScene() != scene) return;
            if (!saved) {
                auto initial = rememberedSetup().value_or(SetupData{});
                if (auto configured = keyboardFromSettingValue(Mod::get()->getSettingValue<std::string>(KEYBOARD_SETTING_KEY))) initial.keyboard = *configured;
                rememberSetup(std::nullopt);
                showSetupPopup(scene, initial);
                return;
            }

            auto mod = Mod::get();
            if (mod->getSavedValue<bool>(KEYBOARD_SETTING_OVERRIDE_KEY, false)) {
                if (auto configured = keyboardFromSettingValue(mod->getSettingValue<std::string>(KEYBOARD_SETTING_KEY))) saved->keyboard = *configured;
            } else {
                syncKeyboardSettingFromSetup(saved->keyboard);
            }
            rememberSetup(saved);
            openInterfacePopup(scene, *saved);
        }
    );
    return true;
}

bool interfaceIsOpen() { return s_activeInterface != nullptr; }

bool bindingCaptureIsActive() { return s_activeInterface && s_activeInterface->isCapturing(); }

ListenerResult handleInterfaceKeyboardInput(KeyboardInputState const& input) {
    if (s_activeInterface) return s_activeInterface->onKeyboardInput(input);
    return ListenerResult::Propagate;
}

void installInterfaceMouseInput() {
#ifdef GEODE_IS_DESKTOP
    MouseMoveEvent().listen([](int32_t, int32_t) {
        if (s_activeInterface) s_activeInterface->updateKeyHover(cocos::getMousePos());
        return ListenerResult::Propagate;
    }).leak();
#endif
}

void refreshInterfaceKeybinds() {
    if (!s_activeInterface) return;
    s_activeInterface->refreshKeybindList();
}

void refreshInterfaceControllerPlayer() {
    if (s_activeInterface) s_activeInterface->updateControllerPlayer();
}

bool navigateInterfaceWithController(NavigationCommand command) {
    return s_activeInterface && s_activeInterface->navigateController(command);
}

bool navigateUKQWithKeyboard(NavigationCommand command) {
    auto scene = CCDirector::get()->getRunningScene();
    if (!scene) return false;
    if (auto setup = findSetupPopup(scene)) {
        if (CCIMEDispatcher::sharedDispatcher()->hasDelegate()) return false;
        return setup->navigateKeyboard(command);
    }
    return s_activeInterface && s_activeInterface->navigateKeyboard(command);
}

bool ownsUKQKeyboardMenu(CCNode* scope) {
    auto setup = findSetupPopup(CCDirector::get()->getRunningScene());
    for (auto node = scope; node; node = node->getParent()) {
        if (node == setup || node == s_activeInterface) return true;
    }
    return false;
}

bool scrollUKQWithKeyboard(CCPoint direction) {
    return s_activeInterface && !findSetupPopup(CCDirector::get()->getRunningScene()) &&
        s_activeInterface->scrollWithKeyboard(direction);
}

void enableUKQKeyboardMenu() {
    if (auto setup = findSetupPopup(CCDirector::get()->getRunningScene())) setup->enableKeyboardNavigation();
    else if (s_activeInterface) s_activeInterface->enableKeyboardNavigation();
}

} // namespace ukq
