#include "UIComponents.hpp"
#include "UIStyle.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include <Geode/cocos/actions/CCActionEase.h>
#include <Geode/cocos/actions/CCActionInterval.h>
#include <Geode/cocos/draw_nodes/CCDrawNode.h>
#include <Geode/cocos/label_nodes/CCLabelTTF.h>
#include <Geode/cocos/menu_nodes/CCMenu.h>
#include <Geode/cocos/menu_nodes/CCMenuItem.h>

using namespace cocos2d;

namespace ukq::ui {
namespace {

// Lay out every model in the same units, then uniformly fit it into the viewport.
constexpr float PITCH = 24.f;
constexpr float ROW_PITCH = 21.f;
constexpr float KEY_GAP = 1.95f;
constexpr float FUNCTION_GAP = 5.f;
constexpr float CASE_PADDING = 8.f;
constexpr float CASE_DEPTH = 9.f;
constexpr float CASE_RADIUS = 12.f;
constexpr float KEY_RADIUS = 3.1f;
constexpr float CAP_RADIUS = 2.55f;
constexpr auto HOVER_ID = "ukq.keyboard.key-hover";

struct KeyColors {
    ccColor4F top;
    ccColor4F edge;
    ccColor4F front;
    ccColor3B legend;
};

constexpr KeyColors NORMAL = {{.165f, .215f, .285f, 1.f}, {.25f, .31f, .39f, 1.f}, {.081f, .117f, .165f, 1.f}, style::TEXT_PRIMARY};
constexpr KeyColors ASSIGNED = {{.155f, .275f, .37f, 1.f}, {.26f, .40f, .52f, 1.f}, {.079f, .15f, .22f, 1.f}, style::TEXT_PRIMARY};
constexpr KeyColors SELECTED = {{.15f, .40f, .58f, 1.f}, {.43f, .71f, .92f, 1.f}, {.13f, .30f, .46f, 1.f}, {250, 253, 255}};
constexpr KeyColors PRESSED = {{.13f, .32f, .46f, 1.f}, {.38f, .60f, .78f, 1.f}, {.095f, .21f, .32f, 1.f}, {250, 253, 255}};
constexpr KeyColors CONFLICT = {{.265f, .174f, .20f, 1.f}, {.36f, .265f, .295f, 1.f}, {.14f, .096f, .115f, 1.f}, style::TEXT_PRIMARY};

KeyColors tintConflict(KeyColors colors) {
    auto tint = [](ccColor4F base, ccColor4F target) {
        return ccc4f(std::lerp(base.r, target.r, .32f), std::lerp(base.g, target.g, .32f),
            std::lerp(base.b, target.b, .32f), base.a);
    };
    colors.top = tint(colors.top, CONFLICT.top);
    colors.edge = tint(colors.edge, CONFLICT.edge);
    colors.front = tint(colors.front, CONFLICT.front);
    return colors;
}

std::string_view displayLegend(KeyboardLayout const& layout, KeyboardKey const& key, size_t index, Language language) {
    switch (key.code) {
        case KEY_Up: return "↑";
        case KEY_Down: return "↓";
        case KEY_Left: return "←";
        case KEY_Right: return "→";
        default: return key.legend.empty() ? keyboardKeyName(layout, index, language) : key.legend;
    }
}

CCNode* keyFace(std::string_view text, CCSize size, KeyColors const& colors, float strokeLimit, bool pressed, bool hoverable,
    float radius = KEY_RADIUS) {
    auto face = CCNode::create();
    face->setContentSize(size);
    face->setAnchorPoint({.5f, .5f});

    auto w = size.width;
    auto h = size.height;
    auto shape = CCDrawNode::create();
    shape->setID("ukq.button.background");
    // The cap travels toward the near edge while the footprint and its hitbox stay fixed.
    auto travel = pressed ? 1.65f : 0.f;
    CCRect cap{1.4f, 4.4f - travel, w - 3.f, h - 5.f};
    auto capRadius = radius - (KEY_RADIUS - CAP_RADIUS);
    drawRoundedSurface(shape, {0.f, 0.f, w, h - .8f}, radius, {.027f, .043f, .068f, 1.f});
    drawRoundedSurface(shape, {.65f, .9f, w - 1.3f, h - 1.8f - travel}, radius, colors.front);
    drawRoundedSurface(shape, cap, capRadius, colors.top, colors.edge, std::min(.52f, strokeLimit));
    face->addChild(shape);

    if (hoverable) {
        auto hover = CCDrawNode::create();
        hover->setID(HOVER_ID);
        // Light the inset rim only, so hovering never washes out the legend.
        constexpr float inset = .65f;
        CCRect rim{cap.origin.x + inset, cap.origin.y + inset, cap.size.width - 2.f * inset, cap.size.height - 2.f * inset};
        drawRoundedSurface(hover, rim, capRadius - inset, {}, {.38f, .53f, .68f, 1.f}, std::min(.65f, strokeLimit));
        hover->setVisible(false);
        face->addChild(hover);
    }

    if (auto legend = label(text, 10.5f, colors.legend)) {
        auto naturalWidth = legend->getContentWidth();
        auto maxWidth = cap.size.width - 3.4f;
        if (naturalWidth > maxWidth) legend->setScale(maxWidth / naturalWidth);
        legend->setID("ukq.button.label");
        legend->setPosition({cap.getMidX(), cap.getMidY()});
        face->addChild(legend);
    }
    return face;
}

class KeycapItem final : public CCMenuItemSprite {
public:
    static KeycapItem* create(std::string_view text, CCSize size, float stroke, bool assigned, bool conflict,
        bool selected, CCObject* target, SEL_MenuHandler callback, float radius = KEY_RADIUS) {
        auto item = new KeycapItem;
        item->m_text = text;
        item->m_stroke = stroke;
        item->m_assigned = assigned;
        item->m_conflict = conflict;
        item->m_radius = radius;
        auto face = item->makeFace(size, selected);
        auto pressed = keyFace(text, size, conflict ? tintConflict(PRESSED) : PRESSED, stroke, true, false, radius);
        if (!item->initWithNormalSprite(face, pressed, nullptr, target, callback)) {
            delete item;
            return nullptr;
        }
        item->autorelease();
        return item;
    }

    void showSelection(bool selected) {
        auto previous = getNormalImage()->getChildByID(HOVER_ID);
        auto face = makeFace(getContentSize(), selected);
        face->getChildByID(HOVER_ID)->setVisible(previous && previous->isVisible());
        setNormalImage(face);
    }

private:
    CCNode* makeFace(CCSize size, bool selected) const {
        auto colors = selected ? (m_conflict ? tintConflict(SELECTED) : SELECTED)
            : m_conflict ? CONFLICT : m_assigned ? ASSIGNED : NORMAL;
        return keyFace(m_text, size, colors, m_stroke, false, true, m_radius);
    }

    std::string m_text;
    float m_stroke = 0.f;
    float m_radius = KEY_RADIUS;
    bool m_assigned = false;
    bool m_conflict = false;
};

void addCase(CCNode* model, CCSize size, float stroke) {
    auto addSurface = [model, size, stroke](std::string_view id, float y, float extraWidth, ccColor4F fill, ccColor4F edge) {
        auto surface = roundedRect(size.width + extraWidth, size.height, CASE_RADIUS, fill, edge, stroke);
        surface->setID(std::string(id));
        surface->setPosition({-extraWidth * .5f, y});
        model->addChild(surface);
    };
    addSurface("ukq.keyboard.shadow", 0.f, 4.f, {.018f, .029f, .044f, .38f}, {});
    addSurface("ukq.keyboard.shell", 2.5f, 0.f, {.079f, .115f, .166f, 1.f}, {.060f, .086f, .124f, 1.f});
    addSurface("ukq.keyboard.deck", CASE_DEPTH, 0.f, {.122f, .170f, .231f, 1.f}, {.27f, .34f, .43f, 1.f});
}

struct Interaction {
    CCObject* target;
    SEL_MenuHandler callback;
    std::optional<size_t> selected;
    KeyboardMarkings const& markings;
};

CCNode* keyboardView(KeyboardLayout const& layout, Language language, CCSize viewport, Interaction const* interaction) {
    auto view = CCNode::create();
    view->setContentSize(viewport);
    view->setAnchorPoint(CCPointZero);
    if (layout.rows.empty() || viewport.width <= 0.f || viewport.height <= 0.f) return view;

    constexpr size_t clusterCount = 3;
    std::array<float, clusterCount> clusterWidths{};
    for (auto const& row : layout.rows) {
        std::array<float, clusterCount> rowWidths{};
        for (auto const& key : row) rowWidths[static_cast<size_t>(key.cluster)] += (key.width + key.gapBefore) * PITCH;
        for (size_t i = 0; i < clusterCount; ++i) clusterWidths[i] = std::max(clusterWidths[i], rowWidths[i]);
    }

    auto functionGap = layout.type == KeyboardType::Percent75 ? 2.f : FUNCTION_GAP;
    auto hasFunctionRow = layout.rows.size() > 5;
    CCSize deck{
        clusterWidths[0] + clusterWidths[1] + clusterWidths[2] - KEY_GAP + 2.f * CASE_PADDING,
        layout.rows.size() * ROW_PITCH - KEY_GAP + (hasFunctionRow ? functionGap : 0.f) + 2.f * CASE_PADDING
    };
    auto scale = std::min(viewport.width / (deck.width + 4.f), viewport.height / (deck.height + CASE_DEPTH));
    auto model = CCNode::create();
    model->setID("ukq.keyboard.model");
    model->setContentSize({deck.width, deck.height + CASE_DEPTH});
    model->setAnchorPoint({.5f, .5f});
    model->setPosition(viewport / 2.f);
    model->setScale(scale);
    view->addChild(model);
    auto strokeLimit = borderWidth(style::ACTIVE_CONTROL_STROKE) / scale;
    addCase(model, deck, std::min(1.f, strokeLimit));

    CCMenu* menu = nullptr;
    if (interaction) {
        menu = CCMenu::create();
        menu->setID("ukq.interface.keyboard");
        menu->setContentSize(model->getContentSize());
        menu->ignoreAnchorPointForPosition(false);
        menu->setAnchorPoint(CCPointZero);
        menu->setPosition(CCPointZero);
        model->addChild(menu, 2);
    }

    std::array<float, clusterCount> const starts = {CASE_PADDING, CASE_PADDING + clusterWidths[0],
        CASE_PADDING + clusterWidths[0] + clusterWidths[1]};
    auto keyIndex = size_t{0};
    auto rowTop = deck.height + CASE_DEPTH - CASE_PADDING;
    for (size_t rowIndex = 0; rowIndex < layout.rows.size(); ++rowIndex) {
        auto next = starts;
        for (auto const& key : layout.rows[rowIndex]) {
            auto index = keyIndex++;
            auto& column = next[static_cast<size_t>(key.cluster)];
            column += key.gapBefore * PITCH;
            auto left = column;
            column += key.width * PITCH;
            if (key.legend.empty() && key.width < 2.f) continue;

            auto size = CCSize{key.width * PITCH - KEY_GAP, key.heightRows * ROW_PITCH - KEY_GAP};
            auto center = ccp(left + size.width * .5f, rowTop - size.height * .5f);
            auto text = displayLegend(layout, key, index, language);
            if (!menu || key.code == KEY_None) {
                auto face = keyFace(text, size, NORMAL, strokeLimit, false, false);
                face->setPosition(center);
                model->addChild(face, 1);
                continue;
            }

            auto selected = interaction->selected == index;
            auto assigned = std::ranges::contains(interaction->markings.assigned, index);
            auto conflict = std::ranges::contains(interaction->markings.conflicts, index);
            auto item = KeycapItem::create(text, size, strokeLimit, assigned, conflict, selected, interaction->target, interaction->callback);
            if (!item) continue;
            item->setContentSize(size);
            item->setAnchorPoint({.5f, .5f});
            item->setPosition(center);
            item->setTag(static_cast<int>(index));
            item->setID("ukq.keyboard.key." + std::to_string(index));
            menu->addChild(item);
        }
        rowTop -= ROW_PITCH + (hasFunctionRow && rowIndex == 0 ? functionGap : 0.f);
    }
    return view;
}

} // namespace

CCNode* keyboardPreview(KeyboardLayout const& layout, Language language, float width, float height) {
    return keyboardView(layout, language, {width, height}, nullptr);
}

CCNode* interactiveKeyboard(KeyboardLayout const& layout, Language language, float width, float height,
    std::optional<size_t> selectedKey, CCObject* target, SEL_MenuHandler callback, KeyboardMarkings markings) {
    auto interaction = Interaction{target, callback, selectedKey, markings};
    return keyboardView(layout, language, {width, height}, &interaction);
}

void setKeycapHovered(CCMenuItemSprite* item, bool hovered) {
    if (auto face = item->getNormalImage()) {
        if (auto highlight = face->getChildByID(HOVER_ID)) highlight->setVisible(hovered);
    }
}

void setKeycapSelected(CCMenuItemSprite* item, bool selected) {
    static_cast<KeycapItem*>(item)->showSelection(selected);
}

CCMenuItemSprite* modelButton(std::string_view text, CCSize size, float radius, bool assigned, bool conflict,
    bool selected, CCObject* target, SEL_MenuHandler callback) {
    return KeycapItem::create(text, size, .52f, assigned, conflict, selected, target, callback, radius);
}

void positionKeyboardModel(CCNode* view, CCRect area, float duration) {
    auto model = view->getChildByID("ukq.keyboard.model");
    if (!model) model = view->getChildByID("ukq.controller.model");
    if (!model) return;
    auto size = model->getContentSize();
    auto scale = std::min(area.size.width / (size.width + 4.f), area.size.height / size.height);
    auto center = ccp(area.getMidX(), area.getMidY());
    model->stopAllActions();
    if (duration <= 0.f) {
        model->setPosition(center);
        model->setScale(scale);
        return;
    }
    model->runAction(CCSpawn::create(
        CCEaseSineOut::create(CCMoveTo::create(duration, center)),
        CCEaseSineOut::create(CCScaleTo::create(duration, scale)), nullptr));
}

} // namespace ukq::ui
