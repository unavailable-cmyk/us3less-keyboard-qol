#include "BindingRecorder.hpp"

#include <algorithm>
#include <utility>

#include <Geode/cocos/label_nodes/CCLabelTTF.h>
#include <Geode/cocos/menu_nodes/CCMenu.h>
#include <Geode/cocos/menu_nodes/CCMenuItem.h>

#include "UIComponents.hpp"
#include "UIStyle.hpp"

using namespace cocos2d;
using namespace geode;

namespace ukq {
namespace {

using namespace ui::style;
constexpr ccColor3B WARNING = {236, 184, 137};

void updateLabel(CCLabelTTF* label, std::string_view text, float width) {
    if (!label) return;
    label->setVisible(!text.empty());
    label->setString(std::string(text).c_str());
    auto naturalWidth = label->getContentWidth();
    label->setScale(naturalWidth > width ? width / naturalWidth : 1.f);
}

CCLabelTTF* addLabel(CCNode* parent, std::string_view id, std::string_view text, float font,
    ccColor3B color, CCPoint center, float width) {
    auto label = ui::label(text, font, color);
    if (!label) return nullptr;
    label->setID(std::string(id));
    label->setPosition(center);
    parent->addChild(label);
    updateLabel(label, text, width);
    return label;
}

} // namespace

BindingRecorder* BindingRecorder::create(Language language, Text heading, std::string_view action,
    std::string_view current, Callback confirm, Callback cancel) {
    auto popup = new BindingRecorder;
    popup->m_confirm = std::move(confirm);
    popup->m_cancel = std::move(cancel);
    if (!popup->init(language, heading, action, current)) {
        delete popup;
        return nullptr;
    }
    popup->autorelease();
    return popup;
}

bool BindingRecorder::init(Language language, Text heading, std::string_view action, std::string_view current) {
    auto viewport = CCDirector::get()->getWinSize();
    m_scale = std::min(viewport.width / 410.f, viewport.height / 312.f);
    auto s = m_scale;
    auto width = 340.f * s;
    auto height = 218.f * s;
    if (!Popup::init(width, height, "square01_001.png")) return false;

    setID("ukq.interface.binding-recorder");
    setColor(ccc3(2, 8, 16));
    setOpacity(170);
    m_bgSprite->setVisible(false);
    m_closeBtn->setVisible(false);

    auto surface = ui::roundedRect(width, height, PANEL_RADIUS * s, PANEL, SECTION_EDGE, ui::borderWidth(PANEL_STROKE));
    surface->setID("ukq.recorder.panel");
    m_mainLayer->addChild(surface);
    auto centerX = width * .5f;
    auto labelWidth = width - 28.f * s;
    addLabel(surface, "ukq.recorder.operation", translate(language, heading), 12.f * s,
        TEXT_SECONDARY, {centerX, 199.f * s}, labelWidth);
    addLabel(surface, "ukq.recorder.action", action, 21.f * s, TEXT_PRIMARY, {centerX, 178.f * s}, labelWidth);

    auto columnWidth = 146.f * s;
    auto chordColumn = [&](bool draft, Text caption) {
        auto x = (draft ? 249.f : 91.f) * s;
        addLabel(surface, draft ? "ukq.recorder.new-caption" : "ukq.recorder.current-caption",
            translate(language, caption), 10.f * s, TEXT_SECONDARY, {x, 150.f * s}, columnWidth);
        auto box = ui::roundedRect(columnWidth, 31.f * s, ROW_RADIUS * s,
            SECTION, draft ? PANEL_EDGE : SECTION_EDGE, ui::borderWidth(ROW_STROKE));
        box->setPosition({x - columnWidth * .5f, 111.f * s});
        surface->addChild(box);
        return addLabel(box, draft ? "ukq.recorder.new" : "ukq.recorder.current", draft ? "" : current,
            15.f * s, TEXT_PRIMARY, {columnWidth * .5f, 15.5f * s}, columnWidth - 14.f * s);
    };
    chordColumn(false, Text::RecorderCurrent);
    m_preview = chordColumn(true, Text::RecorderNew);
    m_hint = addLabel(surface, "ukq.recorder.hint", "", 10.5f * s, TEXT_SECONDARY, {centerX, 99.f * s}, labelWidth);
    m_conflict = addLabel(surface, "ukq.recorder.conflict", "", 10.5f * s, WARNING, {centerX, 81.f * s}, labelWidth);
    m_warning = addLabel(surface, "ukq.recorder.warning", "", 10.5f * s, WARNING, {centerX, 63.f * s}, labelWidth);

    auto menu = CCMenu::create();
    menu->ignoreAnchorPointForPosition(false);
    menu->setContentSize({width, height});
    menu->setAnchorPoint(CCPointZero);
    menu->setPosition(CCPointZero);
    m_mainLayer->addChild(menu, 5);
    auto cancel = ui::button(translate(language, Text::RecorderCancel), 107.f * s, 29.f * s,
        false, this, menu_selector(BindingRecorder::onClose));
    m_confirmButton = ui::button(translate(language, Text::RecorderConfirm), 107.f * s, 29.f * s,
        true, this, menu_selector(BindingRecorder::onConfirm));
    if (!cancel || !m_confirmButton) return false;

    cancel->setID("ukq.recorder.cancel");
    cancel->setPosition({111.f * s, 27.f * s});
    menu->addChild(cancel);
    m_confirmButton->setID("ukq.recorder.confirm");
    m_confirmButton->setPosition({229.f * s, 27.f * s});
    menu->addChild(m_confirmButton);
    m_confirmCaption = static_cast<CCLabelTTF*>(m_confirmButton->getNormalImage()->getChildByID("ukq.button.label"));
    return true;
}

void BindingRecorder::updatePreview(std::string_view chord, std::string_view hint, std::string_view conflict,
    std::string_view warning, bool canConfirm) {
    updateLabel(m_preview, chord, 132.f * m_scale);
    updateLabel(m_hint, hint, 312.f * m_scale);
    updateLabel(m_conflict, conflict, 312.f * m_scale);
    updateLabel(m_warning, warning, 312.f * m_scale);
    m_confirmButton->setEnabled(canConfirm);
    if (m_confirmCaption) m_confirmCaption->setColor(canConfirm ? TEXT_PRIMARY : TEXT_MUTED);
}

void BindingRecorder::dismiss() {
    Popup::onClose(nullptr);
}

void BindingRecorder::onClose(CCObject*) {
    auto keepAlive = Ref(this);
    m_cancel();
}

void BindingRecorder::onConfirm(CCObject*) {
    if (!m_confirmButton->isEnabled()) return;
    auto keepAlive = Ref(this);
    m_confirm();
}

} // namespace ukq
