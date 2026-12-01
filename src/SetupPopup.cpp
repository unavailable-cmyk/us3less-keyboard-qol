#include "SetupPopup.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <utility>

#include <Geode/Geode.hpp>
#include <Geode/cocos/draw_nodes/CCDrawNode.h>
#include <Geode/cocos/label_nodes/CCLabelTTF.h>
#include <Geode/cocos/menu_nodes/CCMenu.h>
#include <Geode/cocos/menu_nodes/CCMenuItem.h>
#include <Geode/utils/async.hpp>

#include "KeyboardLayouts.hpp"
#include "InterfacePopup.hpp"
#include "SetupLayout.hpp"
#include "Translations.hpp"
#include "UIComponents.hpp"
#include "UIStyle.hpp"

using namespace geode::prelude;
using namespace cocos2d;

namespace ukq {
namespace {

using namespace ui::style;

bool s_popupOpen = false;
bool s_layoutLoadPending = false;
bool s_savedSetupLoadPending = false;
constexpr auto SETUP_POPUP_ID = "us3lesscreator.useless-keyboard-qol/setup-popup";

constexpr ccColor3B TEXT_ERROR = {255, 174, 174};

CCLabelTTF* createLabelAt(
    CCNode* parent,
    std::string_view id,
    std::string_view text,
    float size,
    ccColor3B color,
    CCPoint position,
    SetupLayout const& layout
) {
    auto result = ui::label(text, size, color);
    if (result) {
        layout.apply(result, id, position);
        parent->addChild(result);
    }
    return result;
}

CCMenu* createMenu(CCNode* parent, CCSize size) {
    auto menu = CCMenu::create();
    menu->setID("ukq.setup.menu");
    menu->setContentSize(size);
    menu->setAnchorPoint(ccp(0.f, 0.f));
    menu->setPosition(CCPointZero);
    parent->addChild(menu, 10);
    return menu;
}

void addStepProgress(CCNode* content, Language language, int step, CCSize size, float scale, SetupLayout const& layout) {
    auto progress = CCDrawNode::create();
    auto center = size.width * .5f;
    auto y = size.height * .5f - 178.f * scale;
    progress->setContentSize(size);
    progress->setAnchorPoint(CCPointZero);
    progress->drawSegment(ccp(center - 28.f * scale, y), ccp(center + 28.f * scale, y), .7f * scale, SECTION_EDGE);
    progress->drawDot(ccp(center - 30.f * scale, y), step == 1 ? 4.5f * scale : 3.5f * scale, step == 1 ? ACCENT : SECTION_EDGE);
    progress->drawDot(ccp(center + 30.f * scale, y), step == 2 ? 4.5f * scale : 3.5f * scale, step == 2 ? ACCENT : SECTION_EDGE);
    layout.apply(progress, "ukq.setup.progress", CCPointZero);
    content->addChild(progress);

    auto caption = step == 1 ? Text::StepOne : Text::StepTwo;
    createLabelAt(
        content, "ukq.setup.step-caption", translate(language, caption), 11.f * scale,
        TEXT_SECONDARY, ccp(center, size.height * .5f - 194.f * scale), layout
    );
}

} // namespace

SetupPopup* SetupPopup::create(SetupData initial, SetupLayout layout) {
    auto popup = new SetupPopup();
    if (popup->init(initial, std::move(layout))) {
        popup->autorelease();
        return popup;
    }

    delete popup;
    return nullptr;
}

bool SetupPopup::init(SetupData initial, SetupLayout layout) {
    auto visible = CCDirector::get()->getWinSize();
    auto width = std::min(760.f, visible.width * layout.windowWidthRatio);
    auto height = std::min(660.f, visible.height * layout.windowHeightRatio);
    width = std::max(1.f, width);
    height = std::max(1.f, height);

    if (!Popup::init(width, height, "GJ_square01.png")) {
        return false;
    }

    m_data = initial;
    setID(SETUP_POPUP_ID);
    m_layout = std::move(layout);
    m_uiScale = std::min(1.1f, std::min(width / 520.f, height / 460.f));

    m_bgSprite->setVisible(false);
    m_closeBtn->setVisible(false);
    this->setColor(BACKDROP);
    this->setOpacity(255);

    buildCard();
    addKeyMotif();
    auto closeMenu = createMenu(m_mainLayer, m_size);
    closeMenu->setID("ukq.setup.close-menu");
    auto closeSize = m_layout.contentSize("ukq.setup.close", {32.f * m_uiScale, 32.f * m_uiScale});
    auto close = ui::button("×", closeSize.width, closeSize.height, false, this, menu_selector(SetupPopup::onClose));
    if (close) {
        auto cardBounds = m_card->getContentSize();
        auto inset = 25.f * m_uiScale;
        m_layout.apply(close, "ukq.setup.close", m_cardOrigin + ccp(cardBounds.width - inset, cardBounds.height - inset));
        closeMenu->addChild(close);
    }
    buildLanguageStep();
    return true;
}

void SetupPopup::addKeyMotif() {
    auto keys = CCDrawNode::create();
    keys->setID("ukq.setup.key-motif");
    auto size = m_card->getContentSize();
    auto unit = std::min(size.width, size.height) * .044f;
    auto margin = unit * 1.8f;
    auto outline = ui::style::SECTION_EDGE;
    outline.a = .30f;
    constexpr ccColor4F fill = {.14f, .22f, .32f, .30f};
    for (int i = 0; i < 3; ++i) {
        auto offset = i * unit * 1.15f;
        ui::drawRoundedSurface(keys, {margin + offset, size.height - margin - unit, unit, unit},
            unit * .22f, fill, outline, ui::borderWidth(ROW_STROKE));
        ui::drawRoundedSurface(keys, {size.width - margin - unit - offset, margin, unit, unit},
            unit * .22f, fill, outline, ui::borderWidth(ROW_STROKE));
    }
    m_card->addChild(keys);
}

void SetupPopup::buildCard() {
    auto cardSize = m_layout.contentSize(
        "ukq.setup.card", CCSize{m_size.width - 24.f * m_uiScale, m_size.height - 24.f * m_uiScale}
    );
    m_cardOrigin = m_layout.position("ukq.setup.card", ccp((m_size.width - cardSize.width) * .5f, (m_size.height - cardSize.height) * .5f));

    // Keep the layout ID used by existing JSON files for this backing layer.
    auto shadowSize = m_layout.contentSize(
        "ukq.setup.glow", {cardSize.width + 4.f * m_uiScale, cardSize.height + 4.f * m_uiScale}
    );
    auto shadow = ui::roundedRect(
        shadowSize.width, shadowSize.height, PANEL_RADIUS * m_uiScale,
        ccc4f(.03f, .05f, .075f, .45f), {}, 0.f
    );
    m_layout.apply(
        shadow, "ukq.setup.glow",
        m_cardOrigin + ccp((cardSize.width - shadowSize.width) * .5f, (cardSize.height - shadowSize.height) * .5f - 2.f * m_uiScale)
    );
    m_mainLayer->addChild(shadow, 0);
    ui::enter(shadow, shadow->getPosition(), .29f, ccp(shadow->getScaleX(), shadow->getScaleY()));

    m_card = ui::roundedRect(
        cardSize.width, cardSize.height, PANEL_RADIUS * m_uiScale,
        PANEL, PANEL_EDGE, ui::borderWidth(PANEL_STROKE)
    );
    m_layout.apply(m_card, "ukq.setup.card", m_cardOrigin);
    m_mainLayer->addChild(m_card, 1);
    ui::enter(m_card, m_card->getPosition(), .29f, ccp(m_card->getScaleX(), m_card->getScaleY()));
}

void SetupPopup::prepareContent() {
    if (m_content) {
        if (auto menu = static_cast<CCMenu*>(m_content->getChildByID("ukq.setup.menu"))) menu->setEnabled(false);
        m_content->stopAllActions();
        auto oldPosition = m_content->getPosition();
        ui::transitionOut(m_content, oldPosition, .14f);
    }

    auto cardSize = m_card->getContentSize();
    auto nextContent = CCNode::create();
    nextContent->setContentSize(m_layout.contentSize("ukq.setup.content", cardSize));
    nextContent->setAnchorPoint(CCPointZero);
    m_layout.apply(nextContent, "ukq.setup.content", m_cardOrigin);
    m_mainLayer->addChild(nextContent, 2);
    m_content = nextContent;
    m_status = nullptr;
    m_finishButton = nullptr;
    m_preferredNavigationControl = nullptr;
    ui::enter(m_content, m_content->getPosition(), .22f, ccp(m_content->getScaleX(), m_content->getScaleY()));
}

void SetupPopup::buildLanguageStep() {
    prepareContent();

    auto size = m_content->getContentSize();
    auto center = ccp(size.width * .5f, size.height * .5f);
    auto scale = m_uiScale;
    auto language = m_data.language;

    createLabelAt(m_content, "ukq.setup.brand", translate(language, Text::Brand), 13.f * scale, TEXT_SECONDARY, center + ccp(0.f, 177.f * scale), m_layout);
    createLabelAt(m_content, "ukq.setup.welcome", translate(language, Text::Welcome), 32.f * scale, TEXT_PRIMARY, center + ccp(0.f, 140.f * scale), m_layout);
    createLabelAt(m_content, "ukq.setup.language-prompt", translate(language, Text::LanguagePrompt), 16.f * scale, TEXT_SECONDARY, center + ccp(0.f, 105.f * scale), m_layout);
    createLabelAt(m_content, "ukq.setup.language-heading", translate(language, Text::LanguageHeading), 17.f * scale, TEXT_PRIMARY, center + ccp(0.f, 67.f * scale), m_layout);

    auto menu = createMenu(m_content, size);
    constexpr std::array languages = {
        Language::English,
        Language::BrazilianPortuguese,
        Language::Spanish,
    };
    constexpr std::array languageLabels = {
        Text::LanguageEnglish,
        Text::LanguagePortuguese,
        Text::LanguageSpanish,
    };
    constexpr std::array<std::string_view, 3> languageButtonIDs = {
        "ukq.setup.language.en", "ukq.setup.language.pt-br", "ukq.setup.language.es"
    };
    constexpr std::array rowOffsets = {24.f, -24.f, -72.f};
    auto rowWidth = size.width - 84.f * scale;
    auto rowHeight = 39.f * scale;

    for (size_t index = 0; index < languages.size(); ++index) {
        auto selected = languages[index] == language;
        auto buttonSize = m_layout.contentSize(languageButtonIDs[index], {rowWidth, rowHeight});
        auto item = ui::button(
            translate(language, languageLabels[index]), buttonSize.width, buttonSize.height, selected,
            this, menu_selector(SetupPopup::onLanguageSelected)
        );
        item->setTag(static_cast<int>(languages[index]));
        m_layout.apply(item, languageButtonIDs[index], center + ccp(0.f, rowOffsets[index] * scale));
        menu->addChild(item);
        if (selected) m_preferredNavigationControl = item;
    }

    auto continueSize = m_layout.contentSize(
        "ukq.setup.continue", {std::min(244.f * scale, size.width - 100.f * scale), 43.f * scale}
    );
    auto continueButton = ui::button(
        translate(language, Text::Continue), continueSize.width,
        continueSize.height, true, this, menu_selector(SetupPopup::onContinue)
    );
    m_layout.apply(continueButton, "ukq.setup.continue", center + ccp(0.f, -138.f * scale));
    menu->addChild(continueButton);

    addStepProgress(m_content, language, 1, size, scale, m_layout);
    if (m_keyboardNavigation) m_menuFocus.begin(m_mainLayer, m_preferredNavigationControl);
}

void SetupPopup::buildKeyboardStep() {
    prepareContent();

    auto size = m_content->getContentSize();
    auto center = ccp(size.width * .5f, size.height * .5f);
    auto scale = m_uiScale;
    auto language = m_data.language;

    createLabelAt(m_content, "ukq.setup.brand", translate(language, Text::Brand), 13.f * scale, TEXT_SECONDARY, center + ccp(0.f, 183.f * scale), m_layout);
    createLabelAt(m_content, "ukq.setup.keyboard-prompt", translate(language, Text::KeyboardPrompt), 25.f * scale, TEXT_PRIMARY, center + ccp(0.f, 148.f * scale), m_layout);
    auto hint = m_data.keyboard == KeyboardType::Tenkeyless ? Text::TKLHint : Text::KeyboardHint;
    createLabelAt(m_content, "ukq.setup.keyboard-hint", translate(language, hint), 14.f * scale, TEXT_SECONDARY, center + ccp(0.f, 117.f * scale), m_layout);

    auto menu = createMenu(m_content, size);
    constexpr std::array keyboards = {
        KeyboardType::Percent60,
        KeyboardType::Percent65,
        KeyboardType::Percent75,
        KeyboardType::Tenkeyless,
        KeyboardType::FullSize,
    };
    constexpr std::array<std::string_view, 5> keyboardButtonIDs = {
        "ukq.setup.keyboard.tab.60", "ukq.setup.keyboard.tab.65", "ukq.setup.keyboard.tab.75",
        "ukq.setup.keyboard.tab.tkl", "ukq.setup.keyboard.tab.full"
    };

    auto tabGap = 3.f * scale;
    auto tabWidth = (size.width - 54.f * scale - tabGap * (keyboards.size() - 1)) / keyboards.size();
    auto tabsWidth = tabWidth * keyboards.size() + tabGap * (keyboards.size() - 1);
    auto tabsLeft = (size.width - tabsWidth) * .5f;

    for (size_t index = 0; index < keyboards.size(); ++index) {
        auto keyboard = keyboards[index];
        auto buttonSize = m_layout.contentSize(keyboardButtonIDs[index], {tabWidth, 32.f * scale});
        auto item = ui::button(
            keyboardName(language, keyboard), buttonSize.width, buttonSize.height,
            keyboard == m_data.keyboard, this, menu_selector(SetupPopup::onKeyboardSelected)
        );
        item->setTag(static_cast<int>(keyboard));
        m_layout.apply(
            item, keyboardButtonIDs[index],
            ccp(tabsLeft + tabWidth * .5f + index * (tabWidth + tabGap), center.y + 78.f * scale)
        );
        menu->addChild(item);
        if (keyboard == m_data.keyboard) m_preferredNavigationControl = item;
    }

    auto previewSize = m_layout.contentSize("ukq.setup.keyboard.preview", {size.width - 80.f * scale, 154.f * scale});
    auto previewWidth = previewSize.width;
    auto previewHeight = previewSize.height;
    auto previewY = center.y - 19.f * scale;
    auto frameSize = m_layout.contentSize("ukq.setup.keyboard.frame", {previewWidth + 10.f * scale, previewHeight + 10.f * scale});
    auto frame = ui::roundedRect(
        frameSize.width, frameSize.height, SECTION_RADIUS * scale,
        SECTION, SECTION_EDGE, ui::borderWidth(SECTION_STROKE)
    );
    m_layout.apply(frame, "ukq.setup.keyboard.frame", ccp((size.width - frameSize.width) * .5f, previewY - frameSize.height * .5f));
    m_content->addChild(frame);

    auto preview = ui::keyboardPreview(keyboardLayout(m_data.keyboard), language, previewWidth, previewHeight);
    preview->setAnchorPoint(ccp(.5f, .5f));
    m_layout.apply(preview, "ukq.setup.keyboard.preview", ccp(center.x, previewY));
    m_content->addChild(preview, 1);
    ui::enter(preview, preview->getPosition(), .25f, ccp(preview->getScaleX(), preview->getScaleY()));

    createLabelAt(
        m_content, "ukq.setup.keyboard.name", keyboardName(language, m_data.keyboard), 18.f * scale,
        TEXT_PRIMARY, center + ccp(0.f, -119.f * scale), m_layout
    );

    auto backSize = m_layout.contentSize("ukq.setup.back", {124.f * scale, 42.f * scale});
    auto back = ui::button(
        translate(language, Text::Back), backSize.width, backSize.height,
        false, this, menu_selector(SetupPopup::onBack)
    );
    m_layout.apply(back, "ukq.setup.back", center + ccp(-size.width * .25f, -175.f * scale));
    menu->addChild(back);

    auto finishSize = m_layout.contentSize("ukq.setup.finish", {148.f * scale, 42.f * scale});
    m_finishButton = ui::button(
        translate(language, Text::Finish), finishSize.width, finishSize.height,
        true, this, menu_selector(SetupPopup::onFinish)
    );
    m_layout.apply(m_finishButton, "ukq.setup.finish", center + ccp(size.width * .25f, -175.f * scale));
    menu->addChild(m_finishButton);

    m_status = createLabelAt(m_content, "ukq.setup.status", "", 12.f * scale, TEXT_SECONDARY, center + ccp(0.f, -146.f * scale), m_layout);
    if (m_status) m_status->setVisible(false);

    addStepProgress(m_content, language, 2, size, scale, m_layout);
    if (m_keyboardNavigation) m_menuFocus.begin(m_mainLayer, m_preferredNavigationControl);
}

void SetupPopup::onLanguageSelected(CCObject* sender) {
    auto languageIndex = static_cast<CCNode*>(sender)->getTag();
    m_data.language = static_cast<Language>(languageIndex);
    buildLanguageStep();
}

void SetupPopup::onKeyboardSelected(CCObject* sender) {
    auto keyboardIndex = static_cast<CCNode*>(sender)->getTag();
    m_data.keyboard = static_cast<KeyboardType>(keyboardIndex);
    buildKeyboardStep();
}

void SetupPopup::onContinue(CCObject*) {
    buildKeyboardStep();
}

void SetupPopup::onBack(CCObject*) {
    buildLanguageStep();
}

void SetupPopup::onFinish(CCObject*) {
    if (m_saving) return;

    m_saving = true;
    m_finishButton->setEnabled(false);
    setStatus(translate(m_data.language, Text::Saving), TEXT_SECONDARY);

    auto path = Mod::get()->getSaveDir() / SETUP_FILE_NAME;
    auto data = m_data;
    async::spawn(
        [path = std::move(path), data]() -> arc::Future<Result<>> {
            co_return writeSetup(path, data);
        },
        [popup = Ref(this)](Result<> result) mutable {
            popup->onSaveComplete(std::move(result));
        }
    );
}

void SetupPopup::onSaveComplete(Result<> result) {
    m_saving = false;
    m_finishButton->setEnabled(true);

    if (!result) {
        log::error("Unable to save UKQ setup: {}", result.unwrapErr());
        setStatus(translate(m_data.language, Text::SaveError), TEXT_ERROR);
        return;
    }

    rememberSetup(m_data);
    syncKeyboardSettingFromSetup(m_data.keyboard);
    auto scene = CCDirector::get()->getRunningScene();
    this->onClose(nullptr);
    openInterfacePopup(scene, m_data, m_keyboardNavigation);
}

void SetupPopup::setStatus(std::string_view value, ccColor3B color) {
    if (!m_status) return;
    m_status->setString(std::string(value).c_str());
    m_status->setColor(color);
    m_status->setVisible(!value.empty());
}

void SetupPopup::onClose(CCObject* sender) {
    if (m_saving) return;
    s_popupOpen = false;
    m_menuFocus.clear();
    Popup::onClose(sender);
}

void SetupPopup::keyBackClicked() {
    if (m_saving) return;
    Popup::keyBackClicked();
}

bool SetupPopup::closeFromShortcut() {
    if (m_saving) return false;
    onClose(nullptr);
    return true;
}

bool closeSetupFromShortcut(CCScene* scene) {
    auto popup = findSetupPopup(scene);
    return popup && popup->closeFromShortcut();
}

SetupPopup* findSetupPopup(CCScene* scene) {
    return scene && s_popupOpen ? static_cast<SetupPopup*>(scene->getChildByIDRecursive(SETUP_POPUP_ID)) : nullptr;
}

bool SetupPopup::navigateKeyboard(NavigationCommand command) {
    if (!isRunning()) return false;
    if (m_saving) return m_keyboardNavigation;
    auto keepAlive = Ref(this);
    if (command == NavigationCommand::ToggleKeyboard) {
        m_keyboardNavigation = !m_keyboardNavigation;
        if (m_keyboardNavigation) m_menuFocus.begin(m_mainLayer, m_preferredNavigationControl);
        else m_menuFocus.clear();
        return true;
    }
    if (!m_keyboardNavigation) return false;
    m_menuFocus.navigate(m_mainLayer, command);
    return true;
}

void SetupPopup::enableKeyboardNavigation() {
    if (m_saving || !isRunning()) return;
    m_keyboardNavigation = true;
    m_menuFocus.begin(m_mainLayer, m_preferredNavigationControl);
}
void showSetupPopup(CCScene* scene, SetupData initial) {
    if (!scene || s_popupOpen || s_layoutLoadPending || CCDirector::get()->getRunningScene() != scene) return;

    s_layoutLoadPending = true;
    auto configPath = Mod::get()->getConfigDir(false) / "ui" / "SetupPopup.json";
    auto templatePath = Mod::get()->getResourcesDir() / "SetupPopup.json";
    async::spawn(
        [configPath = std::move(configPath), templatePath = std::move(templatePath)]() -> arc::Future<SetupLayout> {
            co_return readSetupLayout(configPath, templatePath);
        },
        [scene = Ref(scene), initial](SetupLayout layout) mutable {
            s_layoutLoadPending = false;
            if (CCDirector::get()->getRunningScene() != scene) return;

            auto popup = SetupPopup::create(initial, std::move(layout));
            if (!popup) {
                log::error("Failed to create the UKQ setup screen");
                return;
            }

            s_popupOpen = true;
            popup->show();
        }
    );
}

void reopenSetupPopup(CCScene* scene) {
    if (!scene || s_popupOpen || s_layoutLoadPending || s_savedSetupLoadPending ||
        CCDirector::get()->getRunningScene() != scene) return;

    s_savedSetupLoadPending = true;
    auto path = Mod::get()->getSaveDir() / "setup.json";
    async::spawn(
        [path = std::move(path)]() -> arc::Future<std::optional<SetupData>> {
            co_return readSetup(path);
        },
        [scene = Ref(scene)](std::optional<SetupData> saved) mutable {
            s_savedSetupLoadPending = false;
            if (CCDirector::get()->getRunningScene() != scene) return;

            rememberSetup(saved);
            auto initial = saved.value_or(SetupData{});
            if (auto configured = keyboardFromSettingValue(Mod::get()->getSettingValue<std::string>("keyboard-type"))) {
                initial.keyboard = *configured;
            }
            showSetupPopup(scene, initial);
        }
    );
}

} // namespace ukq
