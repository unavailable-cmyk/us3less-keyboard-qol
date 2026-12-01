#pragma once

#include <functional>

#include <Geode/ui/Popup.hpp>

#include "BindingActions.hpp"
#include "Translations.hpp"

namespace geode { class TextInput; }

namespace ukq {

class ActionPicker final : public geode::Popup {
public:
    using Assign = std::function<bool(BindingEntry const&, geode::Keybind, bool replace)>;
    using Close = std::function<void(bool saved)>;

    static ActionPicker* create(Language language, geode::Keybind chord, Assign assign, Close close);
    void refreshCatalog();
    bool searchHasFocus() const;
    void endSearchEditing();
    void dismiss();
    void onClose(cocos2d::CCObject*) override;

private:
    enum class List { Actions, Mods, Replacement };

    bool init(Language language, geode::Keybind chord);
    void rebuildFilters();
    void rebuildList(bool keepPosition = false);
    void updateSummary();
    bool matchesFilters(BindingAction const& action) const;
    void chooseAction(ActionId const& action);
    void onConfirm(cocos2d::CCObject*);
    BindingAction const* selectedAction() const;
    BindingEntry const* assignmentTarget() const;
    void finish(bool saved);

    Language m_language{};
    geode::Keybind m_chord;
    Assign m_assign;
    Close m_close;
    ActionCatalog m_catalog;
    ActionCategory m_category = ActionCategory::All;
    ActionStatus m_status = ActionStatus::All;
    List m_list = List::Actions;
    std::string m_query;
    std::string m_modFilter;
    std::optional<ActionId> m_selection;
    std::optional<BindingEntry> m_replacement;
    bool m_canConfirm = false;
    bool m_failed = false;
    float m_scale = 1.f;
    cocos2d::CCNode* m_filters = nullptr;
    cocos2d::CCNode* m_listRoot = nullptr;
    cocos2d::CCNode* m_summary = nullptr;
    geode::TextInput* m_search = nullptr;
};

} // namespace ukq
