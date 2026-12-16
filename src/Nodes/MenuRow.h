#ifndef MENUROW_H
#define MENUROW_H

#include <Core/Types.h>
#include <CZ/Heaven/Bar/HNToggle.h>
#include <CZ/Heaven/HNIconPixels.h>
#include <CZ/Marco/Nodes/MMenuAction.h>

using namespace CZ;

/**
 * @brief A row of a menu: an action, a toggle (with a leading box, or a circle for radio ones) or a
 *        submenu, with what Heaven tells of them.
 *
 * Its submenu is a MenuModel, shown by the MenuSurface it's in (see MenuSurface::enterSubmenu()).
 */
class MenuRow final : public MMenuAction
{
public:
    using MMenuAction::MMenuAction;

    /// An icon of the theme, drawn like the text (empty: none).
    void setIconName(const std::string &iconName) noexcept;

    /// Icon pixels sent by an app: shown instead of the named icon while set. @p flat: tinted with
    /// the text color (a template image) instead of keeping its colors.
    void setIconPixels(const HNIconPixels &pixels, bool flat) noexcept;

    /// Makes it a toggle.
    void setToggle(HNBarAPI::HNToggle::Style style, HNBarAPI::HNToggle::State state) noexcept;

    /// Makes it open @p menu.
    void setModel(MenuModel *menu) noexcept;
    MenuModel *model() const noexcept { return m_model; }

protected:
    void pointerButtonEvent(const CZPointerButtonEvent &e) override;

private:
    void updateIcon() noexcept;
    std::string m_iconName;
    std::shared_ptr<RImage> m_pixels; ///< From HNIconPixels (preferred over m_iconName)
    bool m_pixelsFlat { false };
    MenuModel *m_model { nullptr };
};

/// The rows of a menu, with the bar's measures.
std::unique_ptr<MMenuView> MakeMenuRows() noexcept;

/// The measures of the rows at a UI scale (see Firmament::uiScale()).
MMenuStyle MenuRowStyle(float scale) noexcept;

#endif // MENUROW_H
