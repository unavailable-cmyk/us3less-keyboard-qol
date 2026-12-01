#pragma once

#include <optional>
#include <string>
#include <string_view>

#include <asp/fs/Path.hpp>

namespace ukq {

enum class Language {
    English,
    BrazilianPortuguese,
    Spanish,
};

enum class KeyboardType {
    Percent60,
    Percent65,
    Percent75,
    Tenkeyless,
    FullSize,
};

inline constexpr std::string_view KEYBOARD_SETTING_DEFAULT = "Use setup choice";
inline constexpr std::string_view SETUP_FILE_NAME = "setup.json";

struct SetupData {
    Language language = Language::English;
    KeyboardType keyboard = KeyboardType::Percent60;
};

std::string_view languageID(Language language);
std::string_view keyboardID(KeyboardType keyboard);
std::string_view keyboardSettingValue(KeyboardType keyboard);
std::optional<KeyboardType> keyboardFromSettingValue(std::string_view value);
std::optional<SetupData> readSetup(asp::fs::Path const& path);
geode::Result<> writeSetup(asp::fs::Path const& path, SetupData const& data);
void rememberSetup(std::optional<SetupData> data);
std::optional<SetupData> rememberedSetup();

} // namespace ukq
