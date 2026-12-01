#include "MenuFocus.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <ranges>
#include <vector>

#include <Geode/Geode.hpp>
#include <Geode/binding/BoomScrollLayer.hpp>
#include <Geode/binding/CCTextInputNode.hpp>
#include <Geode/binding/TableView.hpp>
#include <Geode/cocos/extensions/GUI/CCControlExtension/CCControlButton.h>
#include <Geode/cocos/robtop/touch_dispatcher/CCTouchClipper.h>
#include <Geode/ui/ScrollLayer.hpp>
#include <Geode/ui/TextInput.hpp>

#include "UIComponents.hpp"

using namespace cocos2d;
using namespace geode::prelude;

namespace ukq {
namespace {

struct FocusTarget {
    CCNode* node;
    std::string id;
    CCPoint center;
    CCScrollLayerExt* scroll;
};

constexpr auto RING_ID = "ukq.controller-focus";

bool canFocus(CCNode* node) {
    if (auto item = typeinfo_cast<CCMenuItem*>(node)) return item->isEnabled();
    if (auto button = typeinfo_cast<Button*>(node)) return button->isEnabled();
    if (auto button = typeinfo_cast<extension::CCControlButton*>(node)) return button->isEnabled() && button->isTouchEnabled();
    if (auto input = typeinfo_cast<CCTextInputNode*>(node)) return input->isTouchEnabled();
    return typeinfo_cast<TextInput*>(node) != nullptr;
}

void findFocusTargets(CCNode* node, std::string const& id, std::vector<FocusTarget>& out, CCScrollLayerExt* scroll = nullptr) {
    if (!node->isVisible() || node->getID() == RING_ID) return;
    if (auto menu = typeinfo_cast<CCMenu*>(node); menu && (!menu->isEnabled() || !menu->isTouchEnabled())) return;
    if (canFocus(node)) {
        auto size = node->getContentSize();
        if (size.width > 0.f && size.height > 0.f) out.push_back({node, id, node->convertToWorldSpace(size / 2.f), scroll});
        return;
    }
    if (auto viewport = typeinfo_cast<CCScrollLayerExt*>(node)) scroll = viewport;
    size_t index = 0;
    for (auto child : node->getChildrenExt()) {
        auto part = child->getID();
        findFocusTargets(child, id + "/" + (part.empty() ? std::to_string(index) : std::string(part)), out, scroll);
        ++index;
    }
}

bool withinViewport(FocusTarget const& target) {
    auto director = CCDirector::get();
    if (!CCRect{director->getVisibleOrigin(), director->getVisibleSize()}.containsPoint(target.center)) return false;
    for (auto parent = target.node->getParent(); parent; parent = parent->getParent()) {
        if (auto clipper = typeinfo_cast<CCTouchClipper*>(parent); clipper && !clipper->touchInsideClip(target.center)) {
            return false;
        }
    }
    return true;
}

auto firstVisible(std::vector<FocusTarget> const& targets) {
    auto visible = targets | std::views::filter(withinViewport);
    auto first = std::ranges::max_element(visible, {}, [](auto const& item) { return item.center.y; });
    return first == visible.end() ? nullptr : &*first;
}

void revealInScrollLayer(CCNode* target) {
    for (auto parent = target->getParent(); parent; parent = parent->getParent()) {
        auto scroll = typeinfo_cast<CCScrollLayerExt*>(parent);
        if (!scroll || !scroll->m_contentLayer) continue;
        auto bottom = scroll->convertToNodeSpace(target->convertToWorldSpace(CCPointZero)).y;
        auto top = scroll->convertToNodeSpace(target->convertToWorldSpace(target->getContentSize())).y;
        constexpr float padding = 3.f;
        float movement = 0.f;
        if (bottom < padding) movement = padding - bottom;
        else if (top > scroll->getContentHeight() - padding) movement = scroll->getContentHeight() - padding - top;
        if (!movement) continue;
        if (auto geodeScroll = typeinfo_cast<ScrollLayer*>(scroll)) {
            geodeScroll->scrollToFromTop(geodeScroll->getScrollFromTop() + movement);
        } else if (!scroll->m_disableVertical && !scroll->m_disableMovement) {
            scroll->setContentOffset(scroll->m_contentLayer->getPosition() + CCPoint{0.f, movement}, false);
        }
    }
}

bool canReveal(FocusTarget const& target, FocusTarget const& current, CCPoint direction) {
    auto scroll = current.scroll;
    if (!direction.y || !scroll || scroll != target.scroll || !scroll->m_contentLayer) return false;
    if (!typeinfo_cast<ScrollLayer*>(scroll) && (scroll->m_disableMovement || scroll->m_disableVertical)) return false;
    auto local = scroll->convertToNodeSpace(target.center);
    return local.x >= 0.f && local.x <= scroll->getContentWidth();
}

bool scrollsInDirection(CCScrollLayerExt* scroll, CCPoint direction) {
    if (!scroll->m_contentLayer || scroll->m_disableMovement || scroll->m_touchDown) return false;
    if (direction.y) return !scroll->m_disableVertical && scroll->getMinY() < scroll->getMaxY();
    return !scroll->m_disableHorizontal && scroll->m_contentLayer->getScaledContentWidth() > scroll->getContentWidth();
}

bool moveScrollContent(CCScrollLayerExt* scroll, CCPoint delta) {
    auto before = scroll->m_contentLayer->getPosition();
    auto after = before;
    if (delta.y) after.y = std::clamp(before.y + delta.y, scroll->getMinY(), scroll->getMaxY());
    if (delta.x) {
        auto min = scroll->getContentWidth() - scroll->m_contentLayer->getScaledContentWidth();
        after.x = std::clamp(before.x + delta.x, min, 0.f);
    }
    if (std::abs(after.y - before.y) < .5f && std::abs(after.x - before.x) < .5f) return false;
    if (auto geodeScroll = typeinfo_cast<ScrollLayer*>(scroll); geodeScroll && delta.y) {
        geodeScroll->scrollToFromTop(geodeScroll->getScrollFromTop() + (after.y - before.y));
    } else {
        scroll->setContentOffset(after, false);
    }
    return true;
}

bool advanceTable(CCScrollLayerExt* scroll, float direction) {
    auto table = scroll ? typeinfo_cast<TableView*>(scroll) : nullptr;
    return direction && table && scrollsInDirection(table, {0.f, direction}) &&
        moveScrollContent(table, {0.f, -direction * table->getContentHeight() * .28f});
}

bool canScroll(CCNode* node, CCPoint direction) {
    if (auto scroll = typeinfo_cast<CCScrollLayerExt*>(node)) return scrollsInDirection(scroll, direction);
    if (auto pages = typeinfo_cast<BoomScrollLayer*>(node)) {
        return direction.x && !pages->m_touchDisabled && pages->getTotalPages() > 1;
    }
    return false;
}

bool insideScope(CCNode* node, CCNode* scope) {
    for (; node; node = node->getParent()) {
        if (!node->isRunning() || !node->isVisible()) return false;
        if (node == scope) return true;
    }
    return false;
}

void findNearestScroll(CCNode* node, CCPoint origin, CCPoint direction, CCNode*& nearest, float& best) {
    if (!node->isRunning() || !node->isVisible()) return;
    if (canScroll(node, direction)) {
        auto center = node->convertToWorldSpace(node->getContentSize() / 2.f);
        if (withinViewport({node, {}, center, nullptr})) {
            auto distance = ccpDistanceSQ(center, origin);
            if (distance < best) {
                best = distance;
                nearest = node;
            }
        }
    }
    for (auto child : node->getChildrenExt()) findNearestScroll(child, origin, direction, nearest, best);
}

void scrollNode(CCNode* node, CCPoint direction) {
    if (auto scroll = typeinfo_cast<CCScrollLayerExt*>(node)) {
        auto extent = direction.y ? scroll->getContentHeight() : scroll->getContentWidth();
        moveScrollContent(scroll, direction * -std::clamp(extent * .22f, 14.f, 40.f));
        return;
    }
    auto pages = static_cast<BoomScrollLayer*>(node);
    auto count = pages->getTotalPages();
    if (pages->m_pageMoving || count < 2) return;
    auto next = pages->m_page + (direction.x > 0.f ? 1 : -1);
    if (pages->m_looped) next = (next % count + count) % count;
    else next = std::clamp(next, 0, count - 1);
    if (next != pages->m_page) pages->moveToPage(next);
}

void activate(CCNode* node) {
    auto keepAlive = Ref(node);
    if (auto item = typeinfo_cast<CCMenuItem*>(node)) item->activate();
    else if (auto button = typeinfo_cast<Button*>(node)) button->activate();
    else if (auto input = typeinfo_cast<TextInput*>(node)) input->focus();
    else if (auto input = typeinfo_cast<CCTextInputNode*>(node)) input->onClickTrackNode(true);
    else if (auto button = typeinfo_cast<extension::CCControlButton*>(node)) {
        button->sendActionsForControlEvents(extension::CCControlEventTouchUpInside);
    }
}

CCPoint directionFor(NavigationCommand command) {
    switch (command) {
        case NavigationCommand::Up: return {0.f, 1.f};
        case NavigationCommand::Down: return {0.f, -1.f};
        case NavigationCommand::Left: return {-1.f, 0.f};
        case NavigationCommand::Right: return {1.f, 0.f};
        default: return CCPointZero;
    }
}

} // namespace

bool MenuFocus::begin(CCNode* scope, CCNode* preferred) {
    if (m_scope.lock().data() != scope) refresh(scope);
    std::vector<FocusTarget> targets;
    findFocusTargets(scope, "", targets);
    auto current = std::ranges::find(targets, m_id, &FocusTarget::id);
    if (current != targets.end() && withinViewport(*current)) {
        show(current->node, current->id, true);
        return true;
    }
    auto first = std::ranges::find(targets, preferred, &FocusTarget::node);
    auto target = first == targets.end() ? firstVisible(targets) : &*first;
    if (!target) return false;
    show(target->node, target->id, true);
    return true;
}

void MenuFocus::clear() {
    if (auto ring = m_ring.lock()) ring->removeFromParent();
    m_ring = {};
    m_scope = {};
    m_target = {};
    m_id.clear();
}

bool MenuFocus::hasFocus() const {
    auto target = m_target.lock();
    if (!target || !target->getParent() || !canFocus(target)) return false;
    auto ring = m_ring.lock();
    if (!ring || ring->getParent() != target.data()) return false;
    for (auto node = target.data(); node; node = node->getParent()) {
        if (!node->isRunning() || !node->isVisible()) return false;
        if (auto menu = typeinfo_cast<CCMenu*>(node); menu && (!menu->isEnabled() || !menu->isTouchEnabled())) return false;
    }
    return withinViewport({target, {}, target->convertToWorldSpace(target->getContentSize() / 2.f), nullptr});
}

bool MenuFocus::editingText() const {
    auto target = m_target.lock();
    if (!target || !target->isRunning()) return false;
    if (auto geodeInput = typeinfo_cast<TextInput*>(target.data())) return geodeInput->isFocused();
    if (auto nativeInput = typeinfo_cast<CCTextInputNode*>(target.data())) return nativeInput->m_selected;
    return false;
}

bool MenuFocus::endTextEditing() {
    if (!editingText()) return false;
    auto target = m_target.lock();
    if (auto geodeInput = typeinfo_cast<TextInput*>(target.data())) geodeInput->unfocus();
    else if (auto nativeInput = typeinfo_cast<CCTextInputNode*>(target.data())) nativeInput->onClickTrackNode(false);
    return true;
}

void MenuFocus::show(CCNode* target, std::string id, bool reveal) {
    if (auto ring = m_ring.lock()) {
        if (ring->getParent() == target) {
            if (reveal) revealInScrollLayer(target);
            return;
        }
        ring->removeFromParent();
    }
    m_id = std::move(id);
    m_target = WeakRef<CCNode>(target);
    if (reveal) revealInScrollLayer(target);
    auto size = target->getContentSize();
    auto liveWidth = target->convertToWorldSpace({size.width, 0.f}).x - target->convertToWorldSpace(CCPointZero).x;
    auto scale = std::max(.1f, std::abs(liveWidth) / std::max(1.f, size.width));
    auto inset = std::min(2.f / scale, size.height * .12f);
    auto ring = ui::roundedRect(size.width - 2.f * inset, size.height - 2.f * inset, 4.f / scale,
        {}, {.65f, .81f, .94f, .88f}, ui::borderWidth(1.7f) / scale);
    ring->setID(RING_ID);
    ring->setPosition({inset, inset});
    target->addChild(ring, 100);
    m_ring = WeakRef<CCNode>(ring);
}

void MenuFocus::refresh(CCNode* scope) {
    if (!scope || m_scope.lock().data() != scope) {
        clear();
        if (scope) m_scope = WeakRef<CCNode>(scope);
        return;
    }
    if (m_id.empty()) return;
    std::vector<FocusTarget> targets;
    findFocusTargets(scope, "", targets);
    auto found = std::ranges::find(targets, m_id, &FocusTarget::id);
    if (found != targets.end()) show(found->node, found->id, false);
    else {
        if (auto ring = m_ring.lock()) ring->removeFromParent();
        m_ring = {};
        m_target = {};
        m_id.clear();
    }
}

void MenuFocus::focus(CCNode* scope, CCNode* target) {
    if (m_scope.lock().data() != scope) refresh(scope);
    std::vector<FocusTarget> targets;
    findFocusTargets(scope, "", targets);
    auto found = std::ranges::find(targets, target, &FocusTarget::node);
    if (found != targets.end()) show(found->node, found->id, true);
}

bool MenuFocus::navigate(CCNode* scope, NavigationCommand command) {
    if (m_scope.lock().data() != scope) refresh(scope);
    std::vector<FocusTarget> targets;
    findFocusTargets(scope, "", targets);
    if (targets.empty()) return false;
    auto current = std::ranges::find(targets, m_id, &FocusTarget::id);
    if (current == targets.end() || !withinViewport(*current)) {
        if (auto first = firstVisible(targets)) {
            show(first->node, first->id, true);
            return true;
        }
        return false;
    }
    if (command == NavigationCommand::Confirm) {
        show(current->node, current->id, true);
        activate(current->node);
        return true;
    }
    auto direction = directionFor(command);
    auto best = std::numeric_limits<float>::infinity();
    auto next = current;
    for (auto it = targets.begin(); it != targets.end(); ++it) {
        auto delta = it->center - current->center;
        auto along = delta.x * direction.x + delta.y * direction.y;
        if (along < 1.f) continue;
        if (!withinViewport(*it) && !canReveal(*it, *current, direction)) continue;
        auto across = std::abs(delta.x * direction.y - delta.y * direction.x);
        auto score = along + 2.4f * across;
        if (score >= best) continue;
        best = score;
        next = it;
    }
    // Native tables only mount a window of their rows. Ask the table to
    // move when the next row is not available yet, then discover its controls.
    if ((next == current || next->scroll != current->scroll) && advanceTable(current->scroll, direction.y)) {
        auto scroll = current->scroll;
        auto origin = current->center;
        targets.clear();
        findFocusTargets(scope, "", targets);
        auto nearby = targets | std::views::filter([&](auto const& item) {
            return item.scroll == scroll && withinViewport(item);
        });
        auto found = std::ranges::min_element(nearby, {}, [&](auto const& item) {
            return std::abs(item.center.y - origin.y) + 2.4f * std::abs(item.center.x - origin.x);
        });
        if (found != nearby.end()) show(found->node, found->id, true);
        else begin(scope);
        return true;
    }
    if (next != current) endTextEditing();
    show(next->node, next->id, true);
    return true;
}

bool MenuFocus::scroll(CCNode* scope, CCPoint direction) {
    auto focused = m_target.lock();
    auto fromFocus = focused && m_scope.lock().data() == scope && insideScope(focused, scope) && hasFocus();
    auto director = CCDirector::get();
    auto origin = fromFocus ? focused->convertToWorldSpace(focused->getContentSize() / 2.f)
                            : director->getVisibleOrigin() + director->getVisibleSize() / 2.f;
    CCNode* scroll = nullptr;
    if (fromFocus) {
        for (auto node = focused->getParent(); node; node = node->getParent()) {
            if (canScroll(node, direction)) {
                scroll = node;
                break;
            }
            if (node == scope) break;
        }
    }
    if (!scroll) {
        float best = std::numeric_limits<float>::infinity();
        findNearestScroll(scope, origin, direction, scroll, best);
    }
    if (!scroll) return false;

    auto keepScrollAlive = Ref(scroll);
    scrollNode(scroll, direction);
    if (fromFocus && !hasFocus()) {
        std::vector<FocusTarget> targets;
        findFocusTargets(scope, "", targets);
        auto nearby = targets | std::views::filter([&](auto const& target) {
            return insideScope(target.node, scroll) && withinViewport(target);
        });
        auto first = std::ranges::min_element(nearby, {}, [&](auto const& target) {
            return ccpDistanceSQ(target.center, origin);
        });
        if (first != nearby.end()) show(first->node, first->id, false);
    }
    return true;
}

} // namespace ukq
