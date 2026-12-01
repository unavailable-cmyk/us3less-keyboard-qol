#include "UIComponents.hpp"

#include <algorithm>
#include <array>

#include <Geode/cocos/draw_nodes/CCDrawNode.h>

using namespace cocos2d;

namespace ukq::ui {
namespace {

constexpr CCSize MODEL_SIZE{300.f, 204.f};
constexpr ccColor4F DARK_EDGE{.047f, .068f, .095f, 1.f};
constexpr ccColor4F SOFT_EDGE{.26f, .34f, .43f, 1.f};
constexpr ccColor4F INSET{.096f, .138f, .195f, 1.f};

struct ShellStyle {
    float shoulder;
    float grip;
    float waist;
    ccColor4F top;
    ccColor4F side;
};

constexpr std::array SHELLS{
    ShellStyle{108.f, 144.f, 36.f, {.16f, .205f, .27f, 1.f}, {.075f, .11f, .16f, 1.f}},
    ShellStyle{103.f, 140.f, 45.f, {.235f, .30f, .37f, 1.f}, {.108f, .15f, .21f, 1.f}},
    ShellStyle{105.f, 136.f, 53.f, {.155f, .19f, .25f, 1.f}, {.066f, .094f, .136f, 1.f}},
    ShellStyle{113.f, 145.f, 47.f, {.36f, .43f, .54f, 1.f}, {.16f, .22f, .31f, 1.f}},
    ShellStyle{111.f, 140.f, 42.f, {.18f, .23f, .30f, 1.f}, {.077f, .11f, .16f, 1.f}},
    ShellStyle{125.f, 148.f, 44.f, {.132f, .18f, .25f, 1.f}, {.061f, .087f, .124f, 1.f}},
};

std::vector<CCPoint> silhouette(ShellStyle const& style) {
    auto shoulder = style.shoulder;
    auto grip = style.grip;
    std::vector<CCPoint> outline{
        {150.f - shoulder, 166.f}, {150.f - shoulder + 25.f, 176.f}, {110.f, 167.f}, {190.f, 167.f},
        {150.f + shoulder - 25.f, 176.f}, {150.f + shoulder, 166.f}, {150.f + grip - 7.f, 117.f},
        {150.f + grip, 49.f}, {150.f + grip - 12.f, 23.f}, {243.f, 20.f}, {220.f, style.waist},
        {195.f, 49.f}, {105.f, 49.f}, {80.f, style.waist}, {57.f, 20.f},
        {150.f - grip + 12.f, 23.f}, {150.f - grip, 49.f}, {150.f - grip + 7.f, 117.f},
    };
    for (int pass = 0; pass != 2; ++pass) {
        std::vector<CCPoint> rounded;
        rounded.reserve(outline.size() * 2);
        for (size_t i = 0; i < outline.size(); ++i) {
            auto a = outline[i];
            auto b = outline[(i + 1) % outline.size()];
            rounded.push_back(a * .75f + b * .25f);
            rounded.push_back(a * .25f + b * .75f);
        }
        outline = std::move(rounded);
    }
    return outline;
}

void fillShell(CCDrawNode* draw, std::vector<CCPoint> const& outline, float scale, CCPoint offset, ccColor4F color) {
    constexpr CCPoint origin{150.f, 103.f};
    auto transform = [&](CCPoint point) { return origin + (point - origin) * scale + offset; };
    for (size_t i = 0; i < outline.size(); ++i) {
        // These outlines are star-shaped about origin. Triangulate the grip cutout explicitly.
        CCPoint triangle[]{origin + offset, transform(outline[i]), transform(outline[(i + 1) % outline.size()])};
        draw->drawPolygon(triangle, 3, color, 0.f, {});
    }
}

void addShell(CCNode* model, ControllerModel profile) {
    auto const& style = SHELLS[static_cast<size_t>(profile)];
    auto outline = silhouette(style);
    auto shape = CCDrawNode::create();
    fillShell(shape, outline, 1.02f, {0.f, -11.f}, {.022f, .033f, .048f, .75f});
    fillShell(shape, outline, 1.f, {0.f, -8.f}, DARK_EDGE);
    fillShell(shape, outline, .991f, {0.f, -6.f}, style.side);
    fillShell(shape, outline, 1.f, CCPointZero, SOFT_EDGE);
    fillShell(shape, outline, .986f, CCPointZero, style.top);
    model->addChild(shape);

    auto inset = [&](CCRect bounds, float radius, ccColor4F tint) {
        drawRoundedSurface(shape, bounds, radius, tint, DARK_EDGE, .55f);
    };
    switch (profile) {
        case ControllerModel::DualShock4:
        case ControllerModel::DualSense:
            inset({116.f, 112.f, 68.f, 40.f}, 9.f, INSET);
            if (profile == ControllerModel::DualSense)
                drawRoundedSurface(shape, {124.f, 150.f, 52.f, 1.3f}, .6f, {.35f, .58f, .77f, 1.f});
            inset({141.f, 87.f, 18.f, 13.f}, 6.f, INSET);
            break;
        case ControllerModel::JoyConGrip:
            inset({91.f, 39.f, 2.f, 117.f}, 1.f, {.27f, .54f, .66f, 1.f});
            inset({207.f, 39.f, 2.f, 117.f}, 1.f, {.57f, .32f, .35f, 1.f});
            inset({116.f, 62.f, 68.f, 42.f}, 11.f, INSET);
            break;
        default:
            inset({140.f, 130.f, 20.f, 20.f}, 10.f, INSET);
            drawRoundedSurface(shape, {147.f, 137.f, 6.f, 6.f}, 3.f, {.31f, .46f, .60f, 1.f});
            break;
    }
}

} // namespace

CCNode* interactiveController(ControllerModel profile, bool second, std::optional<size_t> selected,
    CCObject* target, SEL_MenuHandler callback, KeyboardMarkings const& markings) {
    auto view = CCNode::create();
    auto model = CCNode::create();
    model->setID("ukq.controller.model");
    model->setContentSize(MODEL_SIZE);
    model->setAnchorPoint({.5f, .5f});
    view->addChild(model);

    auto menu = CCMenu::create();
    menu->setID("ukq.interface.controller");
    menu->setContentSize(MODEL_SIZE);
    menu->ignoreAnchorPointForPosition(false);
    menu->setAnchorPoint(CCPointZero);
    menu->setPosition(CCPointZero);
    menu->setEnabled(target != nullptr);

    auto symmetric = controllerProfile(profile).symmetricSticks;
    auto joyCon = profile == ControllerModel::JoyConGrip;
    auto add = [&](enumKeyCodes key, CCPoint point, CCSize size, float radius, std::string_view legend = {}) {
        auto code = static_cast<size_t>(controllerKeyForPlayer(key, second));
        auto item = modelButton(legend.empty() ? controllerLegend(profile, key) : legend, size, radius,
            std::ranges::contains(markings.assigned, code), std::ranges::contains(markings.conflicts, code),
            selected == code, target, callback);
        if (!item) return;
        item->setContentSize(size);
        item->setAnchorPoint({.5f, .5f});
        item->setPosition(point);
        item->setTag(static_cast<int>(code));
        item->setID("ukq.controller.button." + std::to_string(static_cast<int>(key)));
        menu->addChild(item);
    };

    for (bool right : {false, true}) {
        auto x = right ? 230.f : 70.f;
        add(right ? CONTROLLER_RT : CONTROLLER_LT, {x, 188.f}, {46.f, 17.f}, 6.f);
        add(right ? CONTROLLER_RB : CONTROLLER_LB, {x, 171.f}, {51.f, 16.f}, 5.f);
    }
    add(CONTROLLER_Back, {symmetric ? 98.f : 126.f, symmetric ? 146.f : 119.f}, {30.f, 16.f}, 7.f);
    add(CONTROLLER_Start, {symmetric ? 202.f : 174.f, symmetric ? 146.f : 119.f}, {30.f, 16.f}, 7.f);

    auto diamond = [&](CCPoint center, float spacing, CCSize size, float radius,
        std::array<enumKeyCodes, 4> keys, bool arrows) {
        constexpr std::array<CCPoint, 4> directions{{{0.f, -1.f}, {1.f, 0.f}, {0.f, 1.f}, {-1.f, 0.f}}};
        constexpr std::array<std::string_view, 4> glyphs{"↓", "→", "↑", "←"};
        for (size_t i = 0; i < keys.size(); ++i) {
            add(keys[i], center + directions[i] * spacing, size, radius, arrows ? glyphs[i] : std::string_view{});
        }
    };
    diamond({joyCon ? 249.f : 229.f, 123.f}, 17.f, {20.f, 20.f}, 10.f,
        {CONTROLLER_A, CONTROLLER_B, CONTROLLER_Y, CONTROLLER_X}, false);
    diamond(symmetric ? CCPoint{72.f, 121.f} : joyCon ? CCPoint{51.f, 74.f} : CCPoint{88.f, 76.f},
        13.f, {17.f, 17.f}, joyCon ? 8.f : 4.f, {CONTROLLER_Down, CONTROLLER_Right, CONTROLLER_Up, CONTROLLER_Left}, true);

    auto stick = [&](CCPoint center, enumKeyCodes click, std::array<enumKeyCodes, 4> directions) {
        auto well = roundedRect(42.f, 42.f, 21.f, INSET, DARK_EDGE, .7f);
        well->setPosition(center - CCPoint{21.f, 21.f});
        model->addChild(well, 1);
        diamond(center, 25.f, {15.f, 14.f}, 5.f, directions, true);
        add(click, center, {32.f, 32.f}, 16.f);
    };
    stick(symmetric ? CCPoint{112.f, 69.f} : CCPoint{joyCon ? 49.f : 68.f, 132.f}, CONTROLLER_L3,
        {CONTROLLER_LTHUMBSTICK_DOWN, CONTROLLER_LTHUMBSTICK_RIGHT, CONTROLLER_LTHUMBSTICK_UP, CONTROLLER_LTHUMBSTICK_LEFT});
    stick({joyCon ? 248.f : symmetric ? 188.f : 179.f, joyCon ? 65.f : 69.f}, CONTROLLER_R3,
        {CONTROLLER_RTHUMBSTICK_DOWN, CONTROLLER_RTHUMBSTICK_RIGHT, CONTROLLER_RTHUMBSTICK_UP, CONTROLLER_RTHUMBSTICK_LEFT});
    addShell(model, profile);
    model->addChild(menu, 2);
    return view;
}

} // namespace ukq::ui
