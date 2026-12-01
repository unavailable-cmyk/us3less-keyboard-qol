#pragma once

#include <optional>
#include <string_view>
#include <vector>

#include <Geode/Geode.hpp>
#include <Geode/ui/Button.hpp>

#include "KeyboardLayouts.hpp"
#include "ControllerLayouts.hpp"

namespace ukq::ui {

float borderWidth(float pixelsAt1080p);

void drawRoundedSurface(
    cocos2d::CCDrawNode* draw,
    cocos2d::CCRect bounds,
    float radius,
    cocos2d::ccColor4F fill,
    cocos2d::ccColor4F outline = {},
    float outlineWidth = 0.f
);

cocos2d::CCNode* roundedRect(
    float width,
    float height,
    float radius,
    cocos2d::ccColor4F fill,
    cocos2d::ccColor4F outline,
    float outlineWidth = 1.f
);

cocos2d::CCLabelTTF* label(std::string_view text, float size, cocos2d::ccColor3B color);

cocos2d::CCMenuItemSprite* button(
    std::string_view text,
    float width,
    float height,
    bool selected,
    cocos2d::CCObject* target,
    cocos2d::SEL_MenuHandler callback,
    bool assigned = false
);

geode::Button* actionButton(
    std::string_view text,
    float width,
    float height,
    bool selected,
    geode::Button::ButtonCallback callback,
    bool assigned = false
);

cocos2d::CCNode* keyboardPreview(KeyboardLayout const& layout, Language language, float width, float height);
struct KeyboardMarkings {
    std::vector<size_t> assigned;
    std::vector<size_t> conflicts;
};

cocos2d::CCNode* interactiveKeyboard(
    KeyboardLayout const& layout,
    Language language,
    float width,
    float height,
    std::optional<size_t> selectedKey,
    cocos2d::CCObject* target,
    cocos2d::SEL_MenuHandler callback,
    KeyboardMarkings markings = {}
);
void setKeycapHovered(cocos2d::CCMenuItemSprite* item, bool hovered);
void setKeycapSelected(cocos2d::CCMenuItemSprite* item, bool selected);
void positionKeyboardModel(cocos2d::CCNode* view, cocos2d::CCRect area, float duration = 0.f);

cocos2d::CCMenuItemSprite* modelButton(std::string_view text, cocos2d::CCSize size, float radius,
    bool assigned, bool conflict, bool selected, cocos2d::CCObject* target, cocos2d::SEL_MenuHandler callback);
cocos2d::CCNode* interactiveController(ControllerModel model, bool second, std::optional<size_t> selected,
    cocos2d::CCObject* target, cocos2d::SEL_MenuHandler callback, KeyboardMarkings const& markings);

void enter(
    cocos2d::CCNode* node,
    cocos2d::CCPoint destination,
    float duration = .28f,
    cocos2d::CCPoint destinationScale = cocos2d::CCPoint{1.f, 1.f}
);
void transitionOut(cocos2d::CCNode* node, cocos2d::CCPoint destination, float duration = .16f);

} // namespace ukq::ui
