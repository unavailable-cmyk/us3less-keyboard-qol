#pragma once

#include <string>

#include <Geode/utils/cocos.hpp>

namespace ukq {

enum class NavigationCommand { ToggleKeyboard, PreviousTab, NextTab, Confirm, Up, Down, Left, Right };

class MenuFocus {
public:
    bool begin(cocos2d::CCNode* scope, cocos2d::CCNode* preferred = nullptr);
    bool navigate(cocos2d::CCNode* scope, NavigationCommand command);
    bool scroll(cocos2d::CCNode* scope, cocos2d::CCPoint direction);
    void focus(cocos2d::CCNode* scope, cocos2d::CCNode* target);
    void refresh(cocos2d::CCNode* scope);
    void clear();
    bool hasFocus() const;
    bool editingText() const;
    bool endTextEditing();

private:
    void show(cocos2d::CCNode* target, std::string id, bool reveal);

    geode::WeakRef<cocos2d::CCNode> m_scope;
    geode::WeakRef<cocos2d::CCNode> m_target;
    geode::WeakRef<cocos2d::CCNode> m_ring;
    std::string m_id;
};

} // namespace ukq
