#include <Nodes/MenuRow.h>
#include <Core/Firmament.h>
#include <CZ/Marco/Nodes/MMenuView.h>

using CZ::HNBarAPI::HNToggle;

MMenuStyle MenuRowStyle(float scale) noexcept
{
    MMenuStyle style;
    style.scale = scale;
    style.fontSize = ITEM_FONT_SIZE;
    style.fontWeight = SkFontStyle::kMedium_Weight;
    style.paddingTop = 4.f;
    style.paddingBottom = 5.f;
    style.gap = 8.f;
    style.iconSize = MENU_ICON_SIZE;
    return style;
}

std::unique_ptr<MMenuView> MakeMenuRows() noexcept
{
    auto rows { std::make_unique<MMenuView>() };
    rows->setStyle(MenuRowStyle(1.f));
    rows->setClearsOnLeave(false); // E.g. while the pointer goes back to the bar
    return rows;
}

void MenuRow::setIconName(const std::string &iconName) noexcept
{
    m_iconName = iconName;
    updateIcon();
}

void MenuRow::setIconPixels(const HNIconPixels &pixels, bool flat) noexcept
{
    m_pixels = GetFirm()->assets.imageFromPixels(pixels);
    m_pixelsFlat = flat;
    updateIcon();
}

void MenuRow::updateIcon() noexcept
{
    // Pixels sent by the app first, then the themed icon
    auto image { m_pixels };

    if (!image && !m_iconName.empty())
        image = GetFirm()->assets.loadIcon(m_iconName, Int32(MENU_ICON_SIZE * 2 * TOPBAR_MAX_SCALE));

    // Themed icons are symbolic (tinted like the text); pixels keep their colors unless flat
    setIconProvider(image ? GetFirm()->assets.provider(image) : nullptr, !m_pixels || m_pixelsFlat);
}

void MenuRow::setToggle(HNToggle::Style style, HNToggle::State state) noexcept
{
    // A box (circle, radio) always shown: empty when off, checked (a dot) when on, a dash when mixed
    auto &assets { GetFirm()->assets };
    const bool radio { style == HNToggle::Style::Radio };
    const auto &mark { state == HNToggle::State::Mixed ? (radio ? assets.radioMixed : assets.mixed) :
                       state == HNToggle::State::On    ? (radio ? assets.radio : assets.check) :
                                                         (radio ? assets.radioOff : assets.checkOff) };
    setIconProvider(mark ? assets.provider(mark) : nullptr, true);
}

void MenuRow::setModel(MenuModel *menu) noexcept
{
    m_model = menu;
    showChevron(menu != nullptr);
}

void MenuRow::pointerButtonEvent(const CZPointerButtonEvent &e)
{
    // It opens its submenu on hover: nothing to activate
    if (m_model)
        return AKContainer::pointerButtonEvent(e);

    MMenuAction::pointerButtonEvent(e);
}
