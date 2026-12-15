#include <Nodes/Toggle.h>
#include <Surfaces/MenuSurface.h>
#include <Core/Types.h>
#include <Core/Firmament.h>
#include <Core/Assets.h>
#include <Core/Events/CZPointerButtonEvent.h>
#include <AK/AKTheme.h>

using CZ::HNBarAPI::HNToggle;

Toggle::Toggle(const std::string &text, AKNode *parent) noexcept :
    MenuItem(parent),
    text(text, this),
    spacer(YGFlexDirectionColumn, false, this)
{
    this->text.setFontStyle(SkFontStyle(
        SkFontStyle::Weight::kMedium_Weight,
        SkFontStyle::Width::kNormal_Width,
        SkFontStyle::Slant::kUpright_Slant));
    spacer.layout().setFlex(10.f);

    // The icon's color is resolved per scheme (see applyColors())
    onColorSchemeChanged.subscribe(this, [this](CZColorScheme){ applyColors(); });

    updateMark();
    icon.setAlignment(CZAlignCenter);
    icon.setSizeMode(AKImageFrame::SizeMode::Contain);
    icon.enableReplaceImageColor(true);
    icon.setColor(AKTheme::Text.resolve(colorScheme()));
    applyUIScale();
}

void Toggle::applyUIScale() noexcept
{
    MenuItem::applyUIScale();
    const float k { m_uiScale };
    layout().setPadding(YGEdgeTop, 4.f * k);
    layout().setPadding(YGEdgeBottom, 5.f * k);
    layout().setPadding(YGEdgeHorizontal, 10.f * k);
    text.setFontSize(ITEM_FONT_SIZE * k);
    icon.layout().setWidth(MENU_ICON_SIZE * k);
    icon.layout().setHeight(MENU_ICON_SIZE * k);

    if (shortcut)
        shortcut->setUIScale(k);
}

Toggle::~Toggle() noexcept {}

void Toggle::setText(const std::string &text) noexcept
{
    this->text.setText(text);
}

void Toggle::setChecked(bool checked) noexcept
{
    setState(checked ? HNToggle::State::On : HNToggle::State::Off);
}

void Toggle::setState(HNToggle::State state) noexcept
{
    m_state = state;
    updateMark();
}

void Toggle::setStyle(HNToggle::Style style) noexcept
{
    m_style = style;
    updateMark();
}

void Toggle::updateMark() noexcept
{
    // A box (circle, radio) always shown: empty when off, checked (a dot) when on, a dash when mixed
    auto &assets { GetFirm()->assets };
    const bool radio { m_style == HNToggle::Style::Radio };

    switch (m_state)
    {
    case HNToggle::State::Mixed:
        assets.show(icon, radio ? assets.radioMixed : assets.mixed);
        break;
    case HNToggle::State::On:
        assets.show(icon, radio ? assets.radio : assets.check);
        break;
    default:
        assets.show(icon, radio ? assets.radioOff : assets.checkOff);
        break;
    }
}

void Toggle::setEnabled(bool enabled) noexcept
{
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    applyColors();
}

void Toggle::setShortcut(const HNShortcut &value) noexcept
{
    if (value.empty())
        return shortcut.reset();

    if (!shortcut)
    {
        shortcut = std::make_unique<ShortcutLabel>(this);
        shortcut->setUIScale(m_uiScale);
    }

    shortcut->setShortcut(value);
    applyColors();
}

void Toggle::setHover(bool hover) noexcept
{
    if (m_hover == hover)
        return;
    m_hover = hover;
    applyColors();
}

void Toggle::pointerButtonEvent(const CZPointerButtonEvent &e)
{
    MenuItem::pointerButtonEvent(e);

    if (e.button != BTN_LEFT || e.pressed || !m_enabled)
        return;

    // Blinks, then runs onClicked and dismisses the whole menu chain (see MenuSurface::activate()).
    MenuSurface::Activate(*this);
}

void Toggle::applyColors() noexcept
{
    const bool hl { m_hover && m_enabled };

    if (hl)
    {
        text.setTextColor(CZAdaptiveColor(0xFFFFFFFF));
        if (shortcut) shortcut->setColor(CZAdaptiveColor(0x42FFFFFF)); // The tertiary label's opacity, always
        icon.setColor(0xFFFFFFFF);
    }
    else
    {
        const CZAdaptiveColor label { m_enabled ? AKTheme::Text : AKTheme::TertiaryLabel };
        text.setTextColor(label);
        if (shortcut) shortcut->setColor(AKTheme::TertiaryLabel); // Enabled or not
        icon.setColor(label.resolve(colorScheme()));
    }
}
