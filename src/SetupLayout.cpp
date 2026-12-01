#include "SetupLayout.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include <asp/fs/fs.hpp>
#include <Geode/utils/file.hpp>

using namespace geode::prelude;
using namespace cocos2d;

namespace ukq {
namespace {

bool readNumber(matjson::Value const& value, double& result) {
    if (!value.isNumber()) return false;
    result = value.asDouble().unwrapOr(std::numeric_limits<double>::quiet_NaN());
    return std::isfinite(result) && std::abs(result) <= 10000.0;
}

std::optional<CCPoint> readPoint(matjson::Value const& value) {
    double x = 0.0;
    double y = 0.0;
    if (!value.isObject() || !readNumber(value["x"], x) || !readNumber(value["y"], y)) {
        return std::nullopt;
    }
    return ccp(static_cast<float>(x), static_cast<float>(y));
}

std::optional<CCSize> readSize(matjson::Value const& value) {
    double width = 0.0;
    double height = 0.0;
    if (!value.isObject() || !readNumber(value["width"], width) || !readNumber(value["height"], height) ||
        width < 1.0 || height < 1.0 || width > 4000.0 || height > 4000.0) {
        return std::nullopt;
    }
    return CCSize{static_cast<float>(width), static_cast<float>(height)};
}

void readNodeOverrides(matjson::Value const& node, SetupLayout& layout) {
    if (!node.isObject()) return;

    auto attributes = node["attributes"];
    if (attributes.isObject()) {
        LayoutNodeOverride parsed;
        parsed.position = readPoint(attributes["position"]);
        parsed.scale = readPoint(attributes["scale"]);
        parsed.contentSize = readSize(attributes["content-size"]);

        double rotation = 0.0;
        if (readNumber(attributes["rotation"], rotation) && std::abs(rotation) <= 360.0) {
            parsed.rotation = static_cast<float>(rotation);
        }
        if (attributes["visible"].isBool()) {
            parsed.visible = attributes["visible"].asBool().unwrapOr(true);
        }

        // The IDs are stable Cocos node names, following the attribute-tree
        // convention used by EasierTextures and HappyTextures.
        if (node["id"].isString()) {
            auto id = node["id"].asString().unwrapOr("");
            if (!id.empty()) layout.nodes.insert_or_assign(id, std::move(parsed));
        }
    }

    auto children = node["children"]["node"];
    if (!children.isObject()) return;
    for (auto const& [id, child] : children) {
        if (!child.isObject()) continue;

        auto childAttributes = child["attributes"];
        if (childAttributes.isObject()) {
            LayoutNodeOverride parsed;
            parsed.position = readPoint(childAttributes["position"]);
            parsed.scale = readPoint(childAttributes["scale"]);
            parsed.contentSize = readSize(childAttributes["content-size"]);

            double rotation = 0.0;
            if (readNumber(childAttributes["rotation"], rotation) && std::abs(rotation) <= 360.0) {
                parsed.rotation = static_cast<float>(rotation);
            }
            if (childAttributes["visible"].isBool()) {
                parsed.visible = childAttributes["visible"].asBool().unwrapOr(true);
            }
            layout.nodes.insert_or_assign(id, std::move(parsed));
        }

        readNodeOverrides(child, layout);
    }
}

SetupLayout parseLayout(matjson::Value const& json) {
    SetupLayout layout;
    auto ukqSchema = json["_ukq"]["version"] == 1;
    auto bridgeSchema = json["_bridge"]["version"] == 1;
    if (!json.isObject() || (!ukqSchema && !bridgeSchema) || !json["after-transition"].isObject()) {
        log::warn("UKQ setup layout JSON has an unsupported schema; using responsive defaults");
        return layout;
    }

    auto window = json["_ukq"]["window"];
    if (window.isObject()) {
        double width = 0.0;
        double height = 0.0;
        if (readNumber(window["width-ratio"], width) && width >= .3 && width <= .95) {
            layout.windowWidthRatio = static_cast<float>(width);
        }
        if (readNumber(window["height-ratio"], height) && height >= .45 && height <= .98) {
            layout.windowHeightRatio = static_cast<float>(height);
        }
    }

    auto rootNodes = json["after-transition"]["children"]["node"];
    if (rootNodes.isObject()) {
        for (auto const& [id, node] : rootNodes) {
            if (!node.isObject()) continue;

            auto attributes = node["attributes"];
            if (attributes.isObject()) {
                LayoutNodeOverride parsed;
                parsed.position = readPoint(attributes["position"]);
                parsed.scale = readPoint(attributes["scale"]);
                parsed.contentSize = readSize(attributes["content-size"]);

                double rotation = 0.0;
                if (readNumber(attributes["rotation"], rotation) && std::abs(rotation) <= 360.0) {
                    parsed.rotation = static_cast<float>(rotation);
                }
                if (attributes["visible"].isBool()) {
                    parsed.visible = attributes["visible"].asBool().unwrapOr(true);
                }
                layout.nodes.insert_or_assign(id, std::move(parsed));
            }

            readNodeOverrides(node, layout);
        }
    }

    return layout;
}

bool writeTemplate(asp::fs::Path const& path, std::string const& contents) {
    auto parent = path.parent();
    if (!parent) return false;

    auto directory = utils::file::createDirectoryAll(*parent);
    if (!directory) {
        log::warn("Could not create UKQ layout config folder: {}", directory.unwrapErr());
        return false;
    }

    auto temporary = path;
    temporary += ".tmp";
    auto write = utils::file::writeString(temporary, contents);
    if (!write) {
        (void) asp::fs::remove(temporary);
        log::warn("Could not seed UKQ setup layout JSON: {}", write.unwrapErr());
        return false;
    }

    auto rename = asp::fs::rename(temporary, path);
    if (!rename) {
        (void) asp::fs::remove(temporary);
        log::warn("Could not install UKQ setup layout JSON: {}", rename.unwrapErr());
        return false;
    }
    return true;
}

} // namespace

CCPoint SetupLayout::position(std::string_view id, CCPoint fallback) const {
    auto found = nodes.find(std::string(id));
    return found != nodes.end() && found->second.position ? *found->second.position : fallback;
}

CCSize SetupLayout::contentSize(std::string_view id, CCSize fallback) const {
    auto found = nodes.find(std::string(id));
    return found != nodes.end() && found->second.contentSize ? *found->second.contentSize : fallback;
}

void SetupLayout::apply(CCNode* node, std::string_view id, CCPoint fallbackPosition) const {
    if (!node) return;
    node->setID(std::string(id));
    node->setPosition(position(id, fallbackPosition));

    auto found = nodes.find(std::string(id));
    if (found == nodes.end()) return;
    auto const& value = found->second;
    if (value.scale) {
        auto x = std::clamp(value.scale->x, .1f, 4.f);
        auto y = std::clamp(value.scale->y, .1f, 4.f);
        node->setScaleX(x);
        node->setScaleY(y);
    }
    if (value.rotation) node->setRotation(*value.rotation);
    if (value.visible) node->setVisible(*value.visible);
}

SetupLayout readSetupLayout(asp::fs::Path const& configPath, asp::fs::Path const& templatePath) {
    auto saved = utils::file::readJson(configPath);
    if (saved) return parseLayout(saved.unwrap());

    // Distinguish an absent file from a malformed edit. A malformed file is
    // preserved and ignored so the user never loses work while tuning.
    auto savedText = utils::file::readString(configPath);
    if (savedText) {
        log::warn("UKQ setup layout JSON is malformed; keeping it untouched and using defaults");
        return {};
    }

    auto packaged = utils::file::readJson(templatePath);
    auto packagedText = utils::file::readString(templatePath);
    if (!packaged || !packagedText) {
        log::warn("UKQ setup layout template is missing; using responsive defaults");
        return {};
    }

    (void) writeTemplate(configPath, packagedText.unwrap());
    return parseLayout(packaged.unwrap());
}

} // namespace ukq
