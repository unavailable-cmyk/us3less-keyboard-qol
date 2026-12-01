#pragma once

#include <functional>

#include <Geode/ui/Popup.hpp>

#include "Translations.hpp"

namespace ukq {

class BindingRecorder final : public geode::Popup {
public:
    using Callback = std::function<void()>;

    static BindingRecorder* create(Language language, Text heading, std::string_view action,
        std::string_view current, Callback confirm, Callback cancel);

    void updatePreview(std::string_view chord, std::string_view hint, std::string_view conflict,
        std::string_view warning, bool canConfirm);
    void dismiss();
    void onClose(cocos2d::CCObject*) override;

private:
    bool init(Language language, Text heading, std::string_view action, std::string_view current);
    void onConfirm(cocos2d::CCObject*);

    Callback m_confirm;
    Callback m_cancel;
    cocos2d::CCLabelTTF* m_preview = nullptr;
    cocos2d::CCLabelTTF* m_hint = nullptr;
    cocos2d::CCLabelTTF* m_conflict = nullptr;
    cocos2d::CCLabelTTF* m_warning = nullptr;
    cocos2d::CCMenuItemSprite* m_confirmButton = nullptr;
    cocos2d::CCLabelTTF* m_confirmCaption = nullptr;
    float m_scale = 1.f;
};

} // namespace ukq
