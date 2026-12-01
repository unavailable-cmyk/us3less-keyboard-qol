#pragma once

#include <Geode/cocos/include/ccTypes.h>

namespace ukq::ui::style {

inline constexpr cocos2d::ccColor3B BACKDROP = {20, 28, 37};
inline constexpr cocos2d::ccColor3B TEXT_PRIMARY = {232, 239, 248};
inline constexpr cocos2d::ccColor3B TEXT_SECONDARY = {164, 187, 210};
inline constexpr cocos2d::ccColor3B TEXT_MUTED = {148, 173, 199};

inline constexpr cocos2d::ccColor4F PANEL = {.088f, .15f, .22f, 1.f};
inline constexpr cocos2d::ccColor4F PANEL_EDGE = {.41f, .59f, .76f, .68f};
inline constexpr cocos2d::ccColor4F SECTION = {.062f, .108f, .165f, 1.f};
inline constexpr cocos2d::ccColor4F SECTION_EDGE = {.27f, .41f, .57f, .69f};
inline constexpr cocos2d::ccColor4F ROW = {.088f, .145f, .212f, 1.f};

inline constexpr cocos2d::ccColor4F CONTROL = {.066f, .117f, .179f, 1.f};
inline constexpr cocos2d::ccColor4F CONTROL_ACTIVE = {.105f, .32f, .49f, 1.f};
inline constexpr cocos2d::ccColor4F ACCENT = {.32f, .74f, .94f, .94f};

inline constexpr float PANEL_RADIUS = 15.f;
inline constexpr float SECTION_RADIUS = 11.f;
inline constexpr float ROW_RADIUS = 7.f;
inline constexpr float CONTROL_RADIUS_RATIO = .24f;

// Stroke widths are specified in screen pixels at 1080p.
inline constexpr float PANEL_STROKE = 1.5f;
inline constexpr float SECTION_STROKE = 1.5f;
inline constexpr float ROW_STROKE = 1.15f;
inline constexpr float CONTROL_STROKE = 1.4f;
inline constexpr float ACTIVE_CONTROL_STROKE = 1.7f;

} // namespace ukq::ui::style
