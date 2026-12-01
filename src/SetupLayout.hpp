#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

#include <asp/fs/Path.hpp>
#include <Geode/Geode.hpp>

namespace ukq {

struct LayoutNodeOverride {
    std::optional<cocos2d::CCPoint> position;
    std::optional<cocos2d::CCPoint> scale;
    std::optional<cocos2d::CCSize> contentSize;
    std::optional<float> rotation;
    std::optional<bool> visible;
};

struct SetupLayout {
    float windowWidthRatio = .50f;
    float windowHeightRatio = .76f;
    std::unordered_map<std::string, LayoutNodeOverride> nodes;

    cocos2d::CCPoint position(std::string_view id, cocos2d::CCPoint fallback) const;
    cocos2d::CCSize contentSize(std::string_view id, cocos2d::CCSize fallback) const;
    void apply(cocos2d::CCNode* node, std::string_view id, cocos2d::CCPoint fallbackPosition) const;
};

// Reads the editable config, seeding it from the packaged template when absent.
// This is called from a Geode worker; all filesystem access stays off the game thread.
SetupLayout readSetupLayout(asp::fs::Path const& configPath, asp::fs::Path const& templatePath);

} // namespace ukq
