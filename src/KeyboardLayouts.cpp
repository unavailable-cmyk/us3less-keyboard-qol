#include "KeyboardLayouts.hpp"

#include <array>

#include "KeybindRegistry.hpp"
#include "Translations.hpp"

namespace ukq {
namespace {

using KeyRow = std::vector<KeyboardKey>;

KeyRow keys(std::initializer_list<KeyboardKey> row) {
    return KeyRow(row);
}

KeyRow functionRow(bool compact) {
    auto row = keys({
        {"Esc"}, {"F1"}, {"F2"}, {"F3"}, {"F4"}, {"F5"}, {"F6"}, {"F7"}, {"F8"},
        {"F9"}, {"F10"}, {"F11"}, {"F12"}
    });
    row[1].gapBefore = compact ? .55f : .65f;
    row[5].gapBefore = compact ? .35f : .5f;
    row[9].gapBefore = row[5].gapBefore;
    return row;
}

void appendCluster(KeyRow& row, KeyCluster cluster, std::initializer_list<KeyboardKey> keys) {
    auto first = row.size();
    row.insert(row.end(), keys);
    for (auto index = first; index < row.size(); ++index) row[index].cluster = cluster;
}

KeyRow numberRow() {
    return keys({
        {"`"}, {"1"}, {"2"}, {"3"}, {"4"}, {"5"}, {"6"}, {"7"}, {"8"}, {"9"},
        {"0"}, {"-"}, {"="}, {"Bksp", 2.f}
    });
}

KeyRow topLetterRow() {
    return keys({
        {"Tab", 1.5f}, {"Q"}, {"W"}, {"E"}, {"R"}, {"T"}, {"Y"}, {"U"}, {"I"},
        {"O"}, {"P"}, {"["}, {"]"}, {"\\", 1.5f}
    });
}

KeyRow homeRow() {
    return keys({
        {"Caps", 1.75f}, {"A"}, {"S"}, {"D"}, {"F"}, {"G"}, {"H"}, {"J"}, {"K"},
        {"L"}, {";"}, {"'"}, {"Enter", 2.25f}
    });
}

KeyRow bottomLetterRow() {
    auto row = keys({
        {"Shift", 2.25f}, {"Z"}, {"X"}, {"C"}, {"V"}, {"B"}, {"N"}, {"M"}, {","},
        {"."}, {"/"}, {"Shift", 2.75f}
    });
    row.front().physicalCode = cocos2d::KEY_LeftShift;
    row.back().physicalCode = cocos2d::KEY_RightShift;
    return row;
}

KeyRow spaceRow() {
    auto row = keys({
        {"Ctrl", 1.25f}, {"Win", 1.25f}, {"Alt", 1.25f}, {"", 6.25f, cocos2d::KEY_Space}, {"Alt", 1.25f},
        {"Fn", 1.25f}, {"Menu", 1.25f}, {"Ctrl", 1.25f}
    });
    row[0].physicalCode = cocos2d::KEY_LeftControl;
    row[2].physicalCode = cocos2d::KEY_LeftMenu;
    row[4].physicalCode = cocos2d::KEY_RightMenu;
    row[7].physicalCode = cocos2d::KEY_RightControl;
    return row;
}

void addCompactNavigation(KeyboardLayout& layout, bool hasFunctionRow) {
    auto first = hasFunctionRow ? 1u : 0u;
    if (hasFunctionRow) {
        // The function groups occupy 14.25 units, leaving two slots for navigation keys.
        layout.rows.front().insert(layout.rows.front().end(), {{"Ins"}, {"Del"}});
    }

    layout.rows[first].push_back({hasFunctionRow ? "Home" : "Del", 1.f, cocos2d::KEY_None, KeyCluster::Main, .25f});
    layout.rows[first + 1].push_back({"PgUp", 1.f, cocos2d::KEY_None, KeyCluster::Main, .25f});
    layout.rows[first + 2].push_back({hasFunctionRow ? "End" : "PgDn", 1.f, cocos2d::KEY_None, KeyCluster::Main, .25f});

    // Fit the inverted-T arrows within the 16.25-unit case. Preserve the sided modifiers.
    auto& shiftRow = layout.rows[first + 3];
    shiftRow.back().width = 2.f;
    shiftRow.push_back({"Up"});
    if (hasFunctionRow) shiftRow.push_back({"PgDn"});

    auto& bottom = layout.rows[first + 4];
    bottom[3].width = 5.5f;
    for (size_t i = 4; i < bottom.size(); ++i) bottom[i].width = 1.f;
    bottom.insert(bottom.end(), {{"Left"}, {"Down"}, {"Right"}});
}

KeyboardLayout makeLayout(KeyboardType type) {
    KeyboardLayout layout{type, {numberRow(), topLetterRow(), homeRow(), bottomLetterRow(), spaceRow()}};
    auto hasFunctionRow = type == KeyboardType::Percent75 ||
        type == KeyboardType::Tenkeyless || type == KeyboardType::FullSize;

    if (hasFunctionRow) {
        layout.rows.insert(layout.rows.begin(), functionRow(type == KeyboardType::Percent75));
    }

    if (type == KeyboardType::Percent65 || type == KeyboardType::Percent75) {
        addCompactNavigation(layout, hasFunctionRow);
    }

    if (type == KeyboardType::Tenkeyless || type == KeyboardType::FullSize) {
        constexpr auto mainRowOffset = 1u;
        constexpr auto clusterGap = 1.15f;
        appendCluster(layout.rows[mainRowOffset], KeyCluster::Navigation, {{"", clusterGap}, {"Ins"}, {"Home"}, {"PgUp"}});
        appendCluster(layout.rows[mainRowOffset + 1], KeyCluster::Navigation, {{"", clusterGap}, {"Del"}, {"End"}, {"PgDn"}});
        appendCluster(layout.rows[mainRowOffset + 2], KeyCluster::Navigation, {{"", clusterGap}, {"", 1.f}, {"", 1.f}, {"", 1.f}});
        appendCluster(layout.rows[mainRowOffset + 3], KeyCluster::Navigation, {{"", clusterGap}, {"", 1.f}, {"Up"}, {"", 1.f}});
        appendCluster(layout.rows[mainRowOffset + 4], KeyCluster::Navigation, {{"", clusterGap}, {"Left"}, {"Down"}, {"Right"}});
    }

    if (type == KeyboardType::FullSize) {
        auto mainRowOffset = 1u;
        using enum cocos2d::enumKeyCodes;
        constexpr auto numpad = KeyCluster::Numpad;
        appendCluster(layout.rows[mainRowOffset], numpad, {{"", 1.25f}, {"Num", 1.f, KEY_Numlock}, {"/", 1.f, KEY_Divide}, {"*", 1.f, KEY_Multiply}, {"-", 1.f, KEY_Subtract}});
        appendCluster(layout.rows[mainRowOffset + 1], numpad, {{"", 1.25f}, {"7", 1.f, KEY_NumPad7}, {"8", 1.f, KEY_NumPad8}, {"9", 1.f, KEY_NumPad9}, {"+", 1.f, KEY_Add}});
        layout.rows[mainRowOffset + 1].back().heightRows = 2;
        appendCluster(layout.rows[mainRowOffset + 2], numpad, {{"", 1.25f}, {"4", 1.f, KEY_NumPad4}, {"5", 1.f, KEY_NumPad5}, {"6", 1.f, KEY_NumPad6}, {"", 1.f, KEY_Add}});
        appendCluster(layout.rows[mainRowOffset + 3], numpad, {{"", 1.25f}, {"1", 1.f, KEY_NumPad1}, {"2", 1.f, KEY_NumPad2}, {"3", 1.f, KEY_NumPad3}, {"Enter", 1.f, KEY_NumEnter}});
        layout.rows[mainRowOffset + 3].back().heightRows = 2;
        appendCluster(layout.rows[mainRowOffset + 4], numpad, {{"", 1.25f}, {"0", 2.f, KEY_NumPad0}, {".", 1.f, KEY_Decimal}, {"", 1.f}, {"", 1.f}});
    }

    for (auto& row : layout.rows) {
        for (auto& key : row) {
            if (key.code != cocos2d::KEY_None) continue;
            if (key.legend.empty()) {
                if (key.width >= 2.f) key.code = cocos2d::KEY_Space;
            } else {
                key.code = keyCodeForLegend(key.legend);
            }
        }
    }

    return layout;
}

std::array<KeyboardLayout, 5> const& allLayouts() {
    static auto layouts = std::array{
        makeLayout(KeyboardType::Percent60),
        makeLayout(KeyboardType::Percent65),
        makeLayout(KeyboardType::Percent75),
        makeLayout(KeyboardType::Tenkeyless),
        makeLayout(KeyboardType::FullSize),
    };
    return layouts;
}

KeyboardKey const* keyAt(KeyboardLayout const& layout, size_t index) {
    for (auto const& row : layout.rows) {
        if (index < row.size()) return &row[index];
        index -= row.size();
    }
    return nullptr;
}

} // namespace

KeyboardLayout const& keyboardLayout(KeyboardType type) {
    auto const& layouts = allLayouts();
    return layouts[static_cast<size_t>(type)];
}

std::string_view keyboardName(Language language, KeyboardType type) {
    switch (type) {
        case KeyboardType::Percent60: return translate(language, Text::Layout60);
        case KeyboardType::Percent65: return translate(language, Text::Layout65);
        case KeyboardType::Percent75: return translate(language, Text::Layout75);
        case KeyboardType::Tenkeyless: return translate(language, Text::LayoutTKL);
        case KeyboardType::FullSize: return translate(language, Text::LayoutFull);
    }
    return "60%";
}

std::string_view keyboardKeyName(KeyboardLayout const& layout, size_t index, Language language) {
    auto key = keyAt(layout, index);
    if (key && !key->legend.empty()) return key->legend;
    if (key && key->width >= 2.f) return translate(language, Text::Space);
    return {};
}

cocos2d::enumKeyCodes keyboardKeyCode(KeyboardLayout const& layout, size_t index) {
    auto key = keyAt(layout, index);
    return key ? key->code : cocos2d::KEY_None;
}

cocos2d::enumKeyCodes keyboardPhysicalKeyCode(KeyboardLayout const& layout, size_t index) {
    auto key = keyAt(layout, index);
    return key ? key->physicalCode : cocos2d::KEY_None;
}

} // namespace ukq
