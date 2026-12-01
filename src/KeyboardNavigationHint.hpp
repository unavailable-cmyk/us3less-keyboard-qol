#pragma once

#include <chrono>
#include <optional>

#include <Geode/Geode.hpp>

#include "SetupData.hpp"

namespace ukq {

class KeyboardNavigationHint {
public:
    void setEnabled(bool enabled);
    void setSavedLanguage(Language language) { m_savedLanguage = language; }
    bool needsUpdate() const;
    bool needsKey() const;
    void update(cocos2d::CCNode* scope);
    bool onKey(cocos2d::CCNode* scope, bool editor, cocos2d::enumKeyCodes key);
    void dismiss();

private:
    using Clock = std::chrono::steady_clock;

    bool m_enabled = false;
    bool m_shown = false;
    Language m_savedLanguage = Language::English;
    Clock::time_point m_idleSince = Clock::now();
    Clock::time_point m_expiresAt;
    std::optional<cocos2d::CCPoint> m_mousePosition;
    geode::Ref<cocos2d::CCNode> m_node;
    geode::WeakRef<cocos2d::CCNode> m_scope;

    void sampleMouse();
};

} // namespace ukq
