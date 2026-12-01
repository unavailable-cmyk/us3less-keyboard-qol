#include "UIComponents.hpp"
#include "UIStyle.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include <Geode/cocos/actions/CCActionEase.h>
#include <Geode/cocos/actions/CCActionInstant.h>
#include <Geode/cocos/actions/CCActionInterval.h>
#include <Geode/cocos/draw_nodes/CCDrawNode.h>
#include <Geode/cocos/label_nodes/CCLabelTTF.h>
#include <Geode/cocos/menu_nodes/CCMenuItem.h>

using namespace cocos2d;
using namespace geode;

namespace ukq::ui {

float borderWidth(float pixelsAt1080p) {
    // Cocos coordinates are logical units. Scale against the viewport height
    // so the stroke occupies the same fraction of a 720p, 1080p, or 4K frame.
    return pixelsAt1080p * CCDirector::get()->getWinSize().height / 1080.f;
}

void drawRoundedSurface(CCDrawNode* draw, CCRect bounds, float radius, ccColor4F fill, ccColor4F outline, float outlineWidth) {
    auto [width, height] = bounds.size;
    if (width <= 0.f || height <= 0.f) return;

    auto halfShortSide = std::min(width, height) * .5f;
    auto stroke = std::clamp(outlineWidth, 0.f, std::min(1.25f, halfShortSide));
    // Leave a short straight segment at the radius limit so adjacent arcs don't share a vertex.
    radius = std::clamp(radius, 0.f, std::max(0.f, halfShortSide - .01f));
    if (radius == 0.f) {
        draw->drawRect(bounds, fill, stroke, outline, BorderAlignment::Inside);
        return;
    }

    // Larger corners get more samples to keep their edges smooth when scaled up.
    constexpr int maxSegments = 16;
    auto segments = std::clamp(static_cast<int>(std::ceil(radius * .85f)), 5, maxSegments);
    constexpr float quarterTurn = std::numbers::pi_v<float> * .5f;
    std::array<CCPoint, 4 * (maxSegments + 1)> points;
    unsigned int count = 0;
    for (int corner = 0; corner < 4; ++corner) {
        auto centerX = bounds.origin.x + (corner == 0 || corner == 3 ? width - radius : radius);
        auto centerY = bounds.origin.y + (corner < 2 ? height - radius : radius);
        for (int step = 0; step <= segments; ++step) {
            auto angle = quarterTurn * (corner + static_cast<float>(step) / segments);
            points[count++] = ccp(centerX + std::cos(angle) * radius, centerY + std::sin(angle) * radius);
        }
    }
    draw->drawPolygon(points.data(), count, fill, stroke, outline, BorderAlignment::Inside);
}

CCNode* roundedRect(float width, float height, float radius, ccColor4F fill, ccColor4F outline, float outlineWidth) {
    auto draw = CCDrawNode::create();
    draw->setAnchorPoint(CCPointZero);
    draw->setContentSize({width, height});
    drawRoundedSurface(draw, {0.f, 0.f, width, height}, radius, fill, outline, outlineWidth);
    return draw;
}

CCLabelTTF* label(std::string_view text, float size, ccColor3B color) {
    auto textValue = std::string(text);
    auto result = CCLabelTTF::create(textValue.c_str(), "Arial", size);
    if (result) {
        result->setColor(color);
    }
    return result;
}

static void fitCaption(CCLabelTTF* caption, float maxWidth) {
    auto naturalWidth = caption->getContentSize().width;
    if (naturalWidth > maxWidth) caption->setScale(maxWidth / naturalWidth);
}

static CCNode* buttonFace(std::string_view text, float width, float height, bool selected, bool assigned) {
    auto face = CCNode::create();
    face->setAnchorPoint(ccp(.5f, .5f));
    face->setContentSize({width, height});

    auto fill = selected ? style::CONTROL_ACTIVE : assigned ? style::ROW : style::CONTROL;
    auto outline = selected ? style::ACCENT : style::SECTION_EDGE;
    auto radius = std::min(width, height) * style::CONTROL_RADIUS_RATIO;
    auto stroke = borderWidth(selected ? style::ACTIVE_CONTROL_STROKE : style::CONTROL_STROKE);
    auto background = roundedRect(width, height, radius, fill, outline, stroke);
    // roundedRect draws from its local origin and has a zero anchor. Keeping
    // it at (0, 0) makes the face and CCMenuItemSprite hit rectangle coincide.
    background->setPosition(CCPointZero);
    background->setID("ukq.button.background");
    face->addChild(background);

    auto textColor = selected ? style::TEXT_PRIMARY : style::TEXT_SECONDARY;
    auto caption = label(text, std::min(18.f, height * .44f), textColor);
    if (caption) {
        caption->setHorizontalAlignment(kCCTextAlignmentCenter);
        fitCaption(caption, std::max(1.f, width - std::min(18.f, width * .18f)));
        caption->setPosition(ccp(width * .5f, height * .5f));
        caption->setID("ukq.button.label");
        face->addChild(caption);
    }

    return face;
}

CCMenuItemSprite* button(
    std::string_view text,
    float width,
    float height,
    bool selected,
    CCObject* target,
    SEL_MenuHandler callback,
    bool assigned
) {
    auto normal = buttonFace(text, width, height, selected, assigned);
    auto pressed = buttonFace(text, width, height, true, assigned);
    auto item = CCMenuItemSprite::create(normal, pressed, target, callback);
    if (item) {
        item->setAnchorPoint(ccp(.5f, .5f));
        item->setContentSize({width, height});
    }
    return item;
}

geode::Button* actionButton(std::string_view text, float width, float height, bool selected, geode::Button::ButtonCallback callback, bool assigned) {
    auto face = buttonFace(text, width, height, selected, assigned);
    auto result = Button::createWithNode(face, std::move(callback));
    if (!result) return nullptr;
    result->setAnchorPoint(ccp(.5f, .5f));
    result->setContentSize({width, height});
    result->setAnimationType(Button::AnimationType::Scale);
    result->setScaleMultiplier(.97f);
    result->setSelectedDuration(.07f);
    result->setUnselectedDuration(.1f);
    result->setDragCancelDistance(10.f);
    return result;
}

void enter(CCNode* node, CCPoint destination, float duration, CCPoint destinationScale) {
    node->stopAllActions();
    if (Mod::get()->getSavedValue<bool>("animations-enabled", true) == false) {
        node->setPosition(destination);
        node->setScaleX(destinationScale.x);
        node->setScaleY(destinationScale.y);
        return;
    }
    constexpr float initialScale = .975f;
    auto anchor = node->getAnchorPoint();
    auto size = node->getContentSize();
    auto initialScaleX = destinationScale.x * initialScale;
    auto initialScaleY = destinationScale.y * initialScale;
    auto centerOffset = ccp((.5f - anchor.x) * size.width, (.5f - anchor.y) * size.height);
    auto initialPosition = destination + ccp(
        centerOffset.x * (1.f - initialScaleX),
        centerOffset.y * (1.f - initialScaleY) - 9.f
    );
    node->setPosition(initialPosition);
    node->setScaleX(initialScaleX);
    node->setScaleY(initialScaleY);

    node->runAction(CCSpawn::create(
        CCEaseSineOut::create(CCMoveTo::create(duration, destination)),
        CCEaseSineOut::create(CCScaleTo::create(duration, destinationScale.x, destinationScale.y)),
        nullptr
    ));
}

void transitionOut(CCNode* node, CCPoint destination, float duration) {
    node->stopAllActions();
    if (Mod::get()->getSavedValue<bool>("animations-enabled", true) == false) {
        node->removeFromParentAndCleanup(true);
        return;
    }
    node->runAction(CCSequence::create(
        CCSpawn::create(
            CCEaseSineIn::create(CCMoveTo::create(duration, destination + ccp(0.f, 7.f))),
            CCEaseSineIn::create(CCScaleTo::create(duration, .98f)),
            nullptr
        ),
        CCRemoveSelf::create(),
        nullptr
    ));
}

} // namespace ukq::ui
