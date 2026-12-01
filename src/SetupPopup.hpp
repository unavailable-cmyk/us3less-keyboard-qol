#pragma once

#include <Geode/ui/Popup.hpp>

#include "MenuFocus.hpp"
#include "SetupData.hpp"
#include "SetupLayout.hpp"

namespace ukq {

class SetupPopup final : public geode::Popup {
public:
    static SetupPopup* create(SetupData initial, SetupLayout layout);

    bool init(SetupData initial, SetupLayout layout);
    void onClose(cocos2d::CCObject* sender) override;
    void keyBackClicked() override;
    bool closeFromShortcut();
    bool navigateKeyboard(NavigationCommand command);
    void enableKeyboardNavigation();

private:
    SetupData m_data;
    SetupLayout m_layout;
    cocos2d::CCNode* m_content = nullptr;
    cocos2d::CCNode* m_card = nullptr;
    cocos2d::CCPoint m_cardOrigin;
    cocos2d::CCLabelTTF* m_status = nullptr;
    cocos2d::CCMenuItemSprite* m_finishButton = nullptr;
    cocos2d::CCMenuItemSprite* m_preferredNavigationControl = nullptr;
    MenuFocus m_menuFocus;
    bool m_keyboardNavigation = false;
    bool m_saving = false;
    float m_uiScale = 1.f;

    void addKeyMotif();
    void buildCard();
    void buildLanguageStep();
    void buildKeyboardStep();
    void prepareContent();
    void onLanguageSelected(cocos2d::CCObject* sender);
    void onKeyboardSelected(cocos2d::CCObject* sender);
    void onContinue(cocos2d::CCObject* sender);
    void onBack(cocos2d::CCObject* sender);
    void onFinish(cocos2d::CCObject* sender);
    void onSaveComplete(geode::Result<> result);
    void setStatus(std::string_view value, cocos2d::ccColor3B color);
};

void showSetupPopup(cocos2d::CCScene* scene, SetupData initial);
void reopenSetupPopup(cocos2d::CCScene* scene);
bool closeSetupFromShortcut(cocos2d::CCScene* scene);
SetupPopup* findSetupPopup(cocos2d::CCScene* scene);

} // namespace ukq
