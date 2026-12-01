#include "ActionPicker.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <utility>

#include <Geode/cocos/label_nodes/CCLabelTTF.h>
#include <Geode/cocos/menu_nodes/CCMenu.h>
#include <Geode/cocos/menu_nodes/CCMenuItem.h>
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/ui/Scrollbar.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/utils/string.hpp>

#include "NativeBindings.hpp"
#include "ControllerLayouts.hpp"
#include "InputShortcut.hpp"
#include "UIComponents.hpp"
#include "UIStyle.hpp"

using namespace cocos2d;
using namespace geode;

namespace ukq {
namespace {

using namespace ui::style;
constexpr ccColor3B WARNING = {236, 184, 137};

constexpr std::array CATEGORIES{Text::PickerAll, Text::InterfaceContextEditor, Text::PickerMenuFeatures,
    Text::PickerLevel, Text::PickerMods};
constexpr std::array STATUSES{Text::PickerAll, Text::PickerUnbound, Text::PickerConflicting};

void addLabel(CCNode* parent, std::string_view text, float size, ccColor3B color, CCPoint point, float width, bool left = false) {
    if (text.empty()) return;
    if (auto label = ui::label(text, size, color)) {
        if (left) label->setAnchorPoint({0.f, .5f});
        auto natural = label->getContentWidth();
        if (natural > width) label->setScale(width / natural);
        label->setPosition(point);
        parent->addChild(label);
    }
}

Button* addButton(CCNode* parent, std::string_view label, CCSize size, CCPoint center, bool selected,
    std::function<void()> callback) {
    auto item = ui::actionButton(label, size.width, size.height, selected, [fn = std::move(callback)](Button* sender) {
        auto keepAlive = Ref(sender);
        fn();
    });
    if (item) {
        item->setPosition(center);
        parent->addChild(item);
    }
    return item;
}

Text contextLabel(KeybindCategory category) {
    switch (category) {
        case KeybindCategory::Editor: return Text::InterfaceContextEditor;
        case KeybindCategory::Gameplay: return Text::InterfaceContextGameplay;
        default: return Text::InterfaceContextUniversal;
    }
}

} // namespace

ActionPicker* ActionPicker::create(Language language, Keybind chord, Assign assign, Close close) {
    auto popup = new ActionPicker;
    popup->m_assign = std::move(assign);
    popup->m_close = std::move(close);
    if (!popup->init(language, chord)) {
        delete popup;
        return nullptr;
    }
    popup->autorelease();
    return popup;
}

bool ActionPicker::init(Language language, Keybind chord) {
    m_language = language;
    m_chord = chord;
    auto viewport = CCDirector::get()->getWinSize();
    m_scale = .94f * std::min(viewport.width / 440.f, viewport.height / 334.f);
    auto s = m_scale;
    auto width = 440.f * s;
    auto height = 334.f * s;
    if (!Popup::init(width, height, "square01_001.png")) return false;

    setID("ukq.interface.action-picker");
    setColor(ccc3(2, 8, 16));
    setOpacity(170);
    m_bgSprite->setVisible(false);
    m_closeBtn->setVisible(false);
    auto surface = ui::roundedRect(width, height, PANEL_RADIUS * s, PANEL, SECTION_EDGE, ui::borderWidth(PANEL_STROKE));
    m_mainLayer->addChild(surface);
    addLabel(surface, translate(language, Text::PickerAddKeybind), 18.f * s, TEXT_PRIMARY,
        {width * .5f, 315.f * s}, width - 30.f * s);
    addLabel(surface, inputBindingName(chord), 12.f * s, TEXT_SECONDARY, {width * .5f, 294.f * s}, width - 30.f * s);

    m_search = TextInput::create(CCSize{width - 26.f * s, 23.f * s}, std::string(translate(language, Text::PickerSearch)));
    if (!m_search) return false;
    m_search->setID("ukq.picker.search");
    m_search->setPosition({width * .5f, 272.f * s});
    m_search->setFontScale(.37f * s);
    m_search->setMaxCharCount(96);
    m_search->setCallback([this](std::string const& value) {
        m_query = utils::string::toLower(value);
        if (m_list != List::Actions) {
            m_list = List::Actions;
            rebuildFilters();
        }
        rebuildList();
    });
    m_mainLayer->addChild(m_search, 4);

    m_filters = CCNode::create();
    m_filters->setID("ukq.picker.filters");
    m_mainLayer->addChild(m_filters, 3);
    m_listRoot = CCNode::create();
    m_listRoot->setID("ukq.picker.list");
    m_mainLayer->addChild(m_listRoot, 2);
    m_summary = CCNode::create();
    m_summary->setID("ukq.picker.summary");
    m_mainLayer->addChild(m_summary, 3);
    refreshCatalog();
    return true;
}

void ActionPicker::refreshCatalog() {
    auto fresh = loadActionCatalog();
    m_catalog = std::move(fresh);
    if (!m_modFilter.empty() && !std::ranges::any_of(m_catalog.mods, [&](auto const& mod) { return mod.first == m_modFilter; })) {
        m_modFilter.clear();
    }
    if (m_selection && !selectedAction()) {
        m_selection.reset();
        m_replacement.reset();
        m_list = List::Actions;
    }
    rebuildFilters();
    rebuildList(true);
}

bool ActionPicker::searchHasFocus() const { return m_search->isFocused(); }

void ActionPicker::endSearchEditing() { m_search->unfocus(); }

void ActionPicker::rebuildFilters() {
    m_filters->removeAllChildrenWithCleanup(true);
    auto s = m_scale;
    auto width = m_size.width;
    auto t = [&](Text id) { return translate(m_language, id); };
    auto column = (width - 26.f * s) / CATEGORIES.size();
    for (size_t i = 0; i < CATEGORIES.size(); ++i) {
        auto category = static_cast<ActionCategory>(i);
        addButton(m_filters, t(CATEGORIES[i]), {column - 3.f * s, 22.f * s},
            {13.f * s + (i + .5f) * column, 245.f * s}, m_category == category, [this, category] {
                m_category = category;
                m_list = List::Actions;
                rebuildFilters();
                rebuildList();
            });
    }
    column = (width - 26.f * s) / STATUSES.size();
    for (size_t i = 0; i < STATUSES.size(); ++i) {
        auto status = static_cast<ActionStatus>(i);
        addButton(m_filters, t(STATUSES[i]), {column - 3.f * s, 20.f * s},
            {13.f * s + (i + .5f) * column, 221.f * s}, m_status == status, [this, status] {
                m_status = status;
                m_list = List::Actions;
                rebuildFilters();
                rebuildList();
            });
    }

    if (m_category != ActionCategory::Mods) return;
    auto found = std::ranges::find_if(m_catalog.mods, [&](auto const& item) { return item.first == m_modFilter; });
    auto name = found == m_catalog.mods.end() ? std::string(t(Text::PickerAllMods)) : found->second;
    name += m_list == List::Mods ? "  ▴" : "  ▾";
    auto button = addButton(m_filters, name, {width - 29.f * s, 21.f * s},
        {width * .5f, 197.f * s}, m_list == List::Mods, [this] {
            m_list = m_list == List::Mods ? List::Actions : List::Mods;
            rebuildFilters();
            rebuildList();
        });
    if (button) button->setID("ukq.picker.mod-filter");
}

bool ActionPicker::matchesFilters(BindingAction const& action) const {
    if (m_category != ActionCategory::All && m_category != action.category) return false;
    if (m_category == ActionCategory::Mods && !m_modFilter.empty() && action.id.first != m_modFilter) return false;
    if (m_status == ActionStatus::Unbound && !action.bindings.empty()) return false;
    if (m_status == ActionStatus::Conflicting && action.conflictingChords == 0) return false;
    for (std::string_view query(m_query); !query.empty();) {
        auto start = query.find_first_not_of(" \t");
        if (start == std::string_view::npos) break;
        query.remove_prefix(start);
        auto end = query.find_first_of(" \t");
        if (action.searchText.find(query.substr(0, end)) == std::string::npos) return false;
        if (end == std::string_view::npos) break;
        query.remove_prefix(end);
    }
    return true;
}

void ActionPicker::rebuildList(bool keepPosition) {
    auto old = static_cast<ScrollLayer*>(m_listRoot->getChildByID("ukq.picker.scroll"));
    auto offset = keepPosition && old ? old->getScrollFromTop() : 0.f;
    m_listRoot->removeAllChildrenWithCleanup(true);
    auto s = m_scale;
    auto width = m_size.width - 40.f * s;
    auto top = (m_category == ActionCategory::Mods ? 182.f : 207.f) * s;
    auto bottom = 91.f * s;
    auto height = top - bottom;
    auto scroll = ScrollLayer::create(CCSize{width, height});
    scroll->setID("ukq.picker.scroll");
    scroll->setAnchorPoint(CCPointZero);
    scroll->setPosition({13.f * s, bottom});
    scroll->enableTouchClipping(true);
    scroll->enableScrollClipping(true);
    m_listRoot->addChild(scroll);

    std::vector<CCNode*> rows;
    auto t = [&](Text id) { return translate(m_language, id); };
    auto addOption = [&](std::string_view name, bool selected, std::function<void()> callback) {
        auto button = ui::actionButton(name, width - 4.f * s, 24.f * s, selected,
            [callback = std::move(callback)](Button* sender) {
                auto keepAlive = Ref(sender);
                callback();
            });
        if (button) {
            button->setSwallowTouches(false);
            rows.push_back(button);
        }
    };

    if (m_list == List::Mods) {
        auto chooseMod = [this](std::string id) {
            m_modFilter = std::move(id);
            m_list = List::Actions;
            rebuildFilters();
            rebuildList();
        };
        addOption(t(Text::PickerAllMods), m_modFilter.empty(), [chooseMod] { chooseMod({}); });
        for (auto const& [id, name] : m_catalog.mods) {
            addOption(name, m_modFilter == id, [chooseMod, id] { chooseMod(id); });
        }
    } else if (m_list == List::Replacement) {
        addOption(t(Text::PickerKeepBindings), !m_replacement, [this] {
            m_list = List::Actions;
            m_replacement.reset();
            rebuildList();
        });
        if (auto action = selectedAction()) {
            for (auto index : action->bindings) {
                auto const& entry = m_catalog.entries[index];
                auto label = std::string(t(Text::PickerReplace)) + ": " + bindingShortcut(entry);
                addOption(label, m_replacement && sameBindingSlot(*m_replacement, entry), [this, entry] {
                    m_replacement = entry;
                    m_failed = false;
                    m_list = List::Actions;
                    rebuildList();
                });
            }
        }
    } else {
        if (auto action = selectedAction(); action && !matchesFilters(*action)) {
            m_selection.reset();
            m_replacement.reset();
        }
        for (auto const& action : m_catalog.actions) {
            if (!matchesFilters(action)) continue;
            auto const& entry = m_catalog.entries[action.representative];
            auto selected = m_selection == action.id;
            auto rowW = width - 4.f * s;
            auto rowH = 35.f * s;
            auto face = ui::roundedRect(rowW, rowH, ROW_RADIUS * s, selected ? CONTROL_ACTIVE : ROW,
                selected ? ACCENT : SECTION_EDGE, ui::borderWidth(ROW_STROKE));
            auto id = action.id;
            auto meta = entry.owner + "  ·  " + std::string(t(contextLabel(entry.category)));
            if (action.conflictingChords) meta += "  ·  " + std::string(t(Text::PickerConflicting)) + " (" + std::to_string(action.conflictingChords) + ")";
            addLabel(face, entry.action, 11.5f * s, TEXT_PRIMARY, {8.f * s, 24.f * s}, rowW - 16.f * s, true);
            addLabel(face, meta, 9.f * s, action.conflictingChords ? WARNING : TEXT_MUTED,
                {8.f * s, 11.5f * s}, rowW * .55f - 9.f * s, true);
            auto shortcuts = action.shortcuts.empty() ? t(Text::PickerUnbound) : std::string_view(action.shortcuts);
            addLabel(face, shortcuts, 9.5f * s, TEXT_SECONDARY, {rowW * .77f, 11.5f * s}, rowW * .42f - 5.f * s);
            auto button = Button::createWithNode(face, [this, id](Button* sender) {
                auto keepAlive = Ref(sender);
                chooseAction(id);
            });
            if (button) {
                button->setSwallowTouches(false);
                button->setDragCancelDistance(8.f);
                button->setAnimationType(Button::AnimationType::Scale);
                button->setScaleMultiplier(.985f);
                rows.push_back(button);
            }
        }
    }

    auto gap = 3.f * s;
    auto total = 0.f;
    for (auto row : rows) total += row->getContentHeight() + gap;
    auto contentHeight = std::max(height, total);
    scroll->m_contentLayer->setContentSize({width, contentHeight});
    scroll->m_contentLayer->setAnchorPoint(CCPointZero);
    auto y = contentHeight;
    for (auto row : rows) {
        auto h = row->getContentHeight();
        row->setAnchorPoint({.5f, .5f});
        row->setPosition({width * .5f, y - h * .5f});
        scroll->m_contentLayer->addChild(row);
        y -= h + gap;
    }
    if (rows.empty()) addLabel(scroll->m_contentLayer, t(Text::PickerNoMatches), 11.f * s, TEXT_MUTED,
        {width * .5f, contentHeight - 17.f * s}, width - 12.f * s);
    if (total > height) {
        if (auto scrollbar = Scrollbar::create(scroll)) {
            scrollbar->setPosition({m_size.width - 19.f * s, bottom + height * .5f});
            m_listRoot->addChild(scrollbar);
        }
    }
    scroll->scrollToFromTop(offset);
    updateSummary();
}

BindingAction const* ActionPicker::selectedAction() const {
    if (!m_selection) return nullptr;
    auto found = std::ranges::find(m_catalog.actions, *m_selection, &BindingAction::id);
    return found == m_catalog.actions.end() ? nullptr : &*found;
}

BindingEntry const* ActionPicker::assignmentTarget() const {
    auto action = selectedAction();
    if (!action) return nullptr;
    if (!m_replacement) return &m_catalog.entries[action->representative];
    for (auto index : action->bindings) {
        auto const& entry = m_catalog.entries[index];
        if (sameBindingSlot(*m_replacement, entry)) return &entry;
    }
    return nullptr;
}

void ActionPicker::chooseAction(ActionId const& id) {
    if (m_selection == id) return;
    m_selection = id;
    m_replacement.reset();
    m_failed = false;
    rebuildList(true);
}

void ActionPicker::updateSummary() {
    m_summary->removeAllChildrenWithCleanup(true);
    auto s = m_scale;
    auto x = m_size.width * .5f;
    auto textWidth = m_size.width - 29.f * s;
    auto t = [&](Text id) { return translate(m_language, id); };
    auto action = selectedAction();
    auto target = assignmentTarget();
    std::string title(t(Text::PickerChooseAction));
    std::string notice;
    std::string conflict;
    m_canConfirm = false;
    if (!action && nativeBindingStatus() == NativeBindingStatus::Unavailable) notice = t(Text::InterfaceNativeUnavailable);
    if (action) {
        auto const& representative = m_catalog.entries[action->representative];
        title = representative.action + "  ·  ";
        title += m_replacement ? std::string(t(Text::PickerReplace)) + ": " + bindingShortcut(*m_replacement)
            : std::string(t(Text::PickerKeepBindings));
        if (!target || m_failed) notice = t(Text::InterfaceBindingSaveFailed);
        if (target) {
            auto native = target->native ? nativeChordFor(m_chord) : std::nullopt;
            auto duplicate = std::ranges::any_of(action->bindings, [&](auto index) {
                auto const& current = m_catalog.entries[index];
                return current.native ? native && current.native->chord == native : current.keybind == m_chord;
            });
            if (target->native && !target->native->editable) notice = t(Text::InterfaceNativeLevelOverride);
            else if (target->native && !native) notice = t(Text::RecorderUnsupported);
            else if (duplicate) notice = t(Text::RecorderDuplicate);
            else {
                m_canConfirm = m_list == List::Actions;
                auto proposed = *target;
                proposed.keybind = native ? Keybind::fromVanillaChord(*native) : m_chord;
                proposed.hasBinding = true;
                if (!m_replacement) proposed.index = std::numeric_limits<size_t>::max();
                auto matches = conflictsFor(proposed, m_catalog.entries);
                if (!matches.empty()) {
                    auto const& first = matches.front();
                    conflict = std::string(t(Text::InterfaceConflicts)) + ": " + first.action + " · " + first.owner;
                    if (matches.size() > 1) conflict += " +" + std::to_string(matches.size() - 1);
                }
            }
        }
    }
    if (m_list == List::Replacement) title = t(Text::PickerChooseReplacement);
    auto systemWarning = isSystemShortcut(m_chord) ? t(Text::InterfaceSystemWarning) : std::string_view{};
    if (isControllerShortcut(m_chord.key) && controllerOpeningShortcutEnabled()) systemWarning = t(Text::ControllerShortcutWarning);
    if (!systemWarning.empty()) {
        if (!notice.empty()) notice += "  ·  ";
        notice += systemWarning;
    }
    addLabel(m_summary, title, 11.f * s, TEXT_PRIMARY, {x, 80.f * s}, textWidth);
    addLabel(m_summary, conflict, 9.5f * s, WARNING, {x, 65.f * s}, textWidth);
    addLabel(m_summary, notice, 9.5f * s, WARNING, {x, 51.f * s}, textWidth);

    addButton(m_summary, t(Text::RecorderCancel), {99.f * s, 26.f * s}, {x - 137.f * s, 24.f * s}, false,
        [this] { finish(false); });
    if (action && !action->bindings.empty()) {
        addButton(m_summary, t(Text::PickerReplaceOption), {127.f * s, 26.f * s}, {x, 24.f * s}, m_list == List::Replacement,
            [this] {
                m_list = m_list == List::Replacement ? List::Actions : List::Replacement;
                rebuildFilters();
                rebuildList();
            });
    }
    if (auto confirm = addButton(m_summary, t(Text::RecorderConfirm), {99.f * s, 26.f * s}, {x + 137.f * s, 24.f * s},
        m_canConfirm, [this] { onConfirm(nullptr); })) confirm->setEnabled(m_canConfirm);
}

void ActionPicker::onConfirm(CCObject*) {
    auto target = assignmentTarget();
    if (!m_canConfirm || !target) return;
    auto entry = *target;
    if (m_assign(entry, m_chord, m_replacement.has_value())) finish(true);
    else {
        m_failed = true;
        refreshCatalog();
    }
}

void ActionPicker::finish(bool saved) {
    auto keepAlive = Ref(this);
    m_close(saved);
}

void ActionPicker::onClose(CCObject*) { finish(false); }

void ActionPicker::dismiss() {
    m_search->unfocus();
    Popup::onClose(nullptr);
}

} // namespace ukq
