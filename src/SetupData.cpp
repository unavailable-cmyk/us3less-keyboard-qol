#include "SetupData.hpp"

#include <asp/fs/fs.hpp>
#include <Geode/utils/file.hpp>

using namespace geode::prelude;

namespace ukq {

static std::optional<SetupData> s_rememberedSetup;

void rememberSetup(std::optional<SetupData> data) {
    s_rememberedSetup = std::move(data);
}

std::optional<SetupData> rememberedSetup() {
    return s_rememberedSetup;
}

std::string_view languageID(Language language) {
    switch (language) {
        case Language::English: return "en";
        case Language::BrazilianPortuguese: return "pt-BR";
        case Language::Spanish: return "es";
    }
    return "en";
}

std::string_view keyboardID(KeyboardType keyboard) {
    switch (keyboard) {
        case KeyboardType::Percent60: return "60";
        case KeyboardType::Percent65: return "65";
        case KeyboardType::Percent75: return "75";
        case KeyboardType::Tenkeyless: return "tkl";
        case KeyboardType::FullSize: return "full";
    }
    return "60";
}

std::string_view keyboardSettingValue(KeyboardType keyboard) {
    switch (keyboard) {
        case KeyboardType::Percent60: return "60%";
        case KeyboardType::Percent65: return "65%";
        case KeyboardType::Percent75: return "75%";
        case KeyboardType::Tenkeyless: return "TKL";
        case KeyboardType::FullSize: return "Full size";
    }
    return "60%";
}

std::optional<KeyboardType> keyboardFromSettingValue(std::string_view value) {
    if (value == "60%") return KeyboardType::Percent60;
    if (value == "65%") return KeyboardType::Percent65;
    if (value == "75%") return KeyboardType::Percent75;
    if (value == "TKL") return KeyboardType::Tenkeyless;
    if (value == "Full size") return KeyboardType::FullSize;
    return std::nullopt;
}

static std::optional<Language> parseLanguage(std::string const& id) {
    if (id == "en") return Language::English;
    if (id == "pt-BR") return Language::BrazilianPortuguese;
    if (id == "es") return Language::Spanish;
    return std::nullopt;
}

static std::optional<KeyboardType> parseKeyboard(std::string const& id) {
    if (id == "60") return KeyboardType::Percent60;
    if (id == "65") return KeyboardType::Percent65;
    if (id == "75") return KeyboardType::Percent75;
    if (id == "tkl") return KeyboardType::Tenkeyless;
    if (id == "full") return KeyboardType::FullSize;
    return std::nullopt;
}

std::optional<SetupData> readSetup(asp::fs::Path const& path) {
    auto parsed = utils::file::readJson(path);
    if (!parsed) return std::nullopt;

    auto const& json = parsed.unwrap();
    auto version = json["version"].asInt().unwrapOr(0);
    auto complete = json["complete"].asBool().unwrapOr(false);
    auto languageText = json["language"].asString().unwrapOr("");
    auto keyboardText = json["keyboard"].asString().unwrapOr("");
    auto language = parseLanguage(languageText);
    auto keyboard = parseKeyboard(keyboardText);

    if (version != 1 || !complete || !language || !keyboard) {
        return std::nullopt;
    }

    return SetupData{*language, *keyboard};
}

geode::Result<> writeSetup(asp::fs::Path const& path, SetupData const& data) {
    auto parent = path.parent();
    if (!parent) {
        return Err("The setup file path does not have a parent directory");
    }

    auto directoryResult = utils::file::createDirectoryAll(*parent);
    if (!directoryResult) {
        return Err(fmt::format("Could not create the setup folder: {}", directoryResult.unwrapErr()));
    }

    auto contents = fmt::format(
        "{{\"version\":1,\"complete\":true,\"language\":\"{}\",\"keyboard\":\"{}\"}}\n",
        languageID(data.language), keyboardID(data.keyboard)
    );

    auto temporaryPath = path;
    temporaryPath += ".tmp";

    auto writeResult = utils::file::writeString(temporaryPath, contents);
    if (!writeResult) {
        (void) asp::fs::remove(temporaryPath);
        return Err(fmt::format("Could not write the setup file: {}", writeResult.unwrapErr()));
    }

    auto renameResult = asp::fs::rename(temporaryPath, path);
    if (!renameResult) {
        auto error = renameResult.unwrapErr();
        (void) asp::fs::remove(temporaryPath);
        return Err(fmt::format("Could not replace the setup file: {}", error));
    }

    return Ok();
}

} // namespace ukq
