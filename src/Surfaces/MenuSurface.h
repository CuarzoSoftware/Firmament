#ifndef MENUSURFACE_H
#define MENUSURFACE_H

#include <Marco/Roles/MMenu.h>
#include <Core/Types.h>
#include <Heaven/Bar/HNMenu.h>
#include <functional>
#include <memory>

using namespace CZ;

/**
 * @brief A dropdown popup that shows one menu's items and can open one submenu at a time.
 *
 * A MenuSurface does not own its content: when a menu is shown, the owner puts that menu's rows
 * (MenuModel::content()) into the surface (see host()). This is the same relationship Firmament has
 * with the topbar menus.
 *
 * Just like Firmament manages the topbar-level menus, a MenuSurface owns two child MenuSurfaces and
 * shows one submenu at a time, alternating between them so that moving the pointer between items
 * swaps the visible submenu smoothly: the outgoing one is only unmapped once the incoming one is
 * about to become visible (via onWillMap / beforeMap).
 *
 * App (Heaven) menus are told when they're shown and closed (HNMenu::aboutToShow() and closed()):
 * submenus wait for the app's answer before opening (Firmament does the same for topbar menus), and
 * the surface sends closed() when it unmaps.
 *
 * The keyboard is MMenu's (a topbar menu grabs it), and Left/Right on a menu with no submenu to
 * open/close switch to the previous/next topbar menu.
 */
class MenuSurface final : public MMenu
{
public:
    MenuSurface() noexcept;

    /// Shows @p menu's rows in this surface (instead of whatever it showed before). No-op if it still
    /// hosts that menu. Passing nullptr just clears the current content.
    void host(MenuModel *menu) noexcept;

    /// Opens this popup under a topbar item (parent = topbar surface), grabbing the keyboard with
    /// @p grab (the event that opened it). @p selectFirst: opened with the keyboard.
    void openUnder(MSurface *parent, AKNode *anchorItem, const CZInputEvent *grab = nullptr, bool selectFirst = false) noexcept;
    /// Opens this popup to the right of a submenu item (parent = the parent popup).
    void openToRight(MSurface *parent, AKNode *anchorItem) noexcept;

    /// Ran once, inside onWillMap, right before the popup becomes visible.
    std::function<void()> beforeMap;

protected:
    void activeItemChanged(MMenuItem *item) noexcept override;
    bool hasSubmenu(const MMenuItem &item) const noexcept override;
    MMenu *shownSubmenu() const noexcept override;
    void enterSubmenu(MMenuItem &item) noexcept override;
    void leaveSubmenu() noexcept override;
    void moveOut(int direction, const CZKeyboardKeyEvent &event) noexcept override;
    void dismiss() noexcept override;

private:
    /// Opens @p item's submenu (after its app updated it, for app menus). @p selectFirst: entered
    /// with the keyboard (its first item gets selected).
    void openSubMenu(MenuRow *item, bool selectFirst = false) noexcept;
    void showSubMenu(MenuRow *item, bool selectFirst) noexcept;
    void closeSubMenu() noexcept;
    void refreshSize() noexcept;

    /// Sizes the popup and its content for the UI scale of the screen it opens on.
    void setUIScale(float scale) noexcept;
    float m_uiScale { 0.f };

    CZWeak<CZ::HNBarAPI::HNMenu> m_hostedHNMenu;              ///< The app menu it shows, if it's one.
    CZWeak<CZ::HNBarAPI::HNMenu> m_shownHNMenu;               ///< The app menu shown while mapped (told when closed).

    // Submenu waiting for its app (see openSubMenu()), and a counter that invalidates late answers.
    CZWeak<MenuRow> m_pendingSubMenu;
    UInt64 m_subMenuRequest { 0 };
    bool m_pendingSelectFirst { false }; ///< Select the pending submenu's first item once open

    // The two pooled submenu surfaces (lazy), and which is the open one / the one being replaced.
    std::unique_ptr<MenuSurface> m_subA, m_subB;
    CZWeak<MenuSurface> subMenu, prevSubMenu;
};

#endif // MENUSURFACE_H
