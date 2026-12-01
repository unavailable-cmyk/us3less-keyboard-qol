#include "KeyboardNavigationHint.hpp"

#ifdef GEODE_IS_DESKTOP

#include <algorithm>
#include <array>
#include <limits>
#include <vector>

#include "ControllerLayouts.hpp"
#include "Translations.hpp"
#include "UIComponents.hpp"
#include "UIStyle.hpp"

using namespace cocos2d;
using namespace geode::prelude;
using namespace std::chrono_literals;

namespace ukq {
namespace {

constexpr auto HINT_SEEN = "keyboard-navigation-hint-seen";
constexpr auto MOUSE_IDLE = 10s;
constexpr auto DISPLAY_TIME = 12s;

std::string shortcutLine(Language language, char const* settingKey, Text direction) {
    auto setting = typeinfo_pointer_cast<KeybindSettingV3>(Mod::get()->getSetting(settingKey));
    if (!setting) return {};
    auto const& bindings = setting->getValue();
    auto first = std::ranges::find_if(bindings, [](Keybind const& binding) {
        return binding.key != KEY_None && binding.key != MOUSE_4 && binding.key != MOUSE_5 &&
            !isControllerKey(binding.key);
    });
    if (first == bindings.end()) return {};
    return fmt::format("{}  {}", translate(language, direction), first->toString());
}

CCNode* makeHint(Language language, bool editor) {
    using namespace ui::style;
    struct ScrollHint {
        char const* setting;
        Text direction;
    };
    constexpr std::array rows{
        ScrollHint{"scroll-up", Text::NavigationHintUp},
        ScrollHint{"scroll-down", Text::NavigationHintDown},
        ScrollHint{"scroll-left", Text::NavigationHintLeft},
        ScrollHint{"scroll-right", Text::NavigationHintRight},
    };
    std::vector<std::string> shortcuts;
    for (auto const& row : rows) {
        auto line = shortcutLine(language, row.setting, row.direction);
        if (!line.empty()) shortcuts.push_back(std::move(line));
    }
    if (editor && shortcuts.empty()) return nullptr;

    constexpr float width = 286.f;
    constexpr float padding = 12.f;
    constexpr float rowHeight = 15.f;
    auto shortcutRows = (shortcuts.size() + 1) / 2;
    auto height = (editor ? 30.f : 47.f) + rowHeight * shortcutRows;
    auto node = CCNode::create();
    node->setID("ukq.keyboard-navigation-hint");
    node->setAnchorPoint({.5f, 0.f});
    node->setContentSize({width, height});
    node->addChild(ui::roundedRect(width, height, ROW_RADIUS, PANEL, SECTION_EDGE, ui::borderWidth(SECTION_STROKE)));

    auto addLine = [&](std::string_view text, float x, float y, float maxWidth, float fontSize, ccColor3B color,
                       bool alignRight = false) {
        auto label = ui::label(text, fontSize, color);
        label->setAnchorPoint({alignRight ? 1.f : 0.f, .5f});
        label->setPosition({x, y});
        if (label->getScaledContentWidth() > maxWidth) {
            label->setScale(label->getScale() * maxWidth / label->getScaledContentWidth());
        }
        node->addChild(label);
    };

    auto title = editor ? Text::NavigationHintEditor : Text::NavigationHintMenu;
    addLine(translate(language, title), padding, height - 15.f, 164.f, 13.f, TEXT_PRIMARY);
    addLine(translate(language, Text::NavigationHintDismiss), width - padding, height - 15.f,
        89.f, 10.f, TEXT_MUTED, true);
    if (!editor) {
        addLine(translate(language, Text::NavigationHintControls), padding, height - 32.f,
            width - padding * 2.f, 11.f, TEXT_SECONDARY);
    }
    for (size_t index = 0; index < shortcuts.size(); ++index) {
        auto x = index % 2 == 0 ? padding : width * .5f + padding * .5f;
        auto y = (editor ? height - 30.f : height - 47.f) - rowHeight * (index / 2);
        addLine(shortcuts[index], x, y, width * .5f - padding * 1.5f, 11.f, TEXT_SECONDARY);
    }
    return node;
}

} // namespace

void KeyboardNavigationHint::setEnabled(bool enabled) {
    m_enabled = enabled;
    m_shown = Mod::get()->getSavedValue<bool>(HINT_SEEN, false);
    m_idleSince = Clock::now();
    if (!enabled) dismiss();
}

bool KeyboardNavigationHint::needsUpdate() const {
    return m_enabled && (!m_shown || m_node);
}

bool KeyboardNavigationHint::needsKey() const {
    return needsUpdate() && (m_node || Clock::now() - m_idleSince >= MOUSE_IDLE);
}

void KeyboardNavigationHint::sampleMouse() {
    auto position = geode::cocos::getMousePos();
    if (m_mousePosition && *m_mousePosition == position) return;
    m_mousePosition = position;
    m_idleSince = Clock::now();
    dismiss();
}

void KeyboardNavigationHint::update(CCNode* scope) {
    sampleMouse();
    if (!scope) m_idleSince = Clock::now();
    if (!m_node) return;
    if (m_scope.lock().data() != scope || Clock::now() >= m_expiresAt) {
        dismiss();
        return;
    }
    auto director = CCDirector::get();
    auto visible = director->getVisibleSize();
    auto origin = director->getVisibleOrigin();
    m_node->setScale(std::min(1.f, visible.width / (m_node->getContentWidth() + 24.f)));
    m_node->setPosition({origin.x + visible.width / 2.f, origin.y + 12.f});
}

bool KeyboardNavigationHint::onKey(CCNode* scope, bool editor, enumKeyCodes key) {
    sampleMouse();
    if (key == KEY_Escape) {
        auto handled = m_node && scope && m_scope.lock().data() == scope;
        dismiss();
        return handled;
    }
    if (!scope || m_shown || Clock::now() - m_idleSince < MOUSE_IDLE) return false;
    auto language = rememberedSetup().value_or(SetupData{m_savedLanguage}).language;
    auto hint = makeHint(language, editor);
    if (!hint) return false;

    m_node = hint;
    m_scope = WeakRef<CCNode>(scope);
    m_expiresAt = Clock::now() + DISPLAY_TIME;
    auto scene = CCDirector::get()->getRunningScene();
    auto top = std::min(scene->getHighestChildZ(), std::numeric_limits<int>::max() - 2);
    scene->addChild(hint, top + 1);
    m_shown = true;
    Mod::get()->setSavedValue<bool>(HINT_SEEN, true);
    update(scope);
    return false;
}

void KeyboardNavigationHint::dismiss() {
    if (m_node) m_node->removeFromParent();
    m_node = nullptr;
    m_scope = {};
}

} // namespace ukq

#endif
