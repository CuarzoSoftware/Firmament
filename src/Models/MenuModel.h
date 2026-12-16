#ifndef MENUMODEL_H
#define MENUMODEL_H

#include <Core/Types.h>
#include <CZ/Marco/Marco.h>
#include <Heaven/Bar/HNObject.h>
#include <Heaven/HNIconPixels.h>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <memory>

using namespace CZ;
using namespace CZ::HNBarAPI;

/**
 * @brief App-side model of a menu.
 *
 * Backed by a Heaven HNMenu, or standalone (nullptr) for the built-in "Desk" and system menus.
 *
 * A menu shows up in two possible ways depending on where it lives:
 *  - as a topbar item (child of a topbar): a TopbarItem per screen.
 *  - as a submenu item (child of another menu): a single MenuRow.
 * The model does NOT own a MenuSurface: it only owns its MMenuView (the item rows). When it
 * is activated, the opener (Firmament for topbar menus, a MenuSurface for submenus) shows that
 * view in one of its two pooled MenuSurfaces. The topbar/submenu nodes point back to the model.
 */
class MenuModel
{
public:
    explicit MenuModel(HNMenu *hnMenu = nullptr) noexcept;
    ~MenuModel();

    static MenuModel *From(HNObject *o) noexcept { return o ? static_cast<MenuModel*>(o->userData) : nullptr; }

    HNMenu *hnMenu() const noexcept { return m_hnMenu; }

    void setTitle(const std::string &title) noexcept;
    const std::string &title() const noexcept { return m_title; }
    void setIconName(const std::string &iconName) noexcept;
    void setIconPixels(const HNIconPixels &pixels, bool flat) noexcept;
    void setEnabled(bool enabled) noexcept;

    /// Hidden by the app (see HNWithVisible): its submenu row is hidden and, if it's a top-level
    /// menu, it's left out of the topbar (see Firmament::renderTopbar()).
    void setVisible(bool visible) noexcept;
    bool visible() const noexcept { return m_visible; }

    MMenuView *content() noexcept;      ///< The item rows (lazy-created); shown in a MenuSurface.

    TopbarItem *topbarItem(TopbarSurface *surface) noexcept;  ///< Per-screen topbar node (lazy).
    void removeTopbarItem(TopbarSurface *surface) noexcept;

    /// Destroys every menu's topbar node for @p surface (called when its screen is unplugged, so a
    /// later surface reusing the same address doesn't pick up stale nodes).
    static void RemoveTopbarItems(TopbarSurface *surface) noexcept;
    void detachTopbarItems() noexcept;

    MenuRow *subMenuItem() noexcept;             ///< Single submenu node (lazy).
    void detachSubMenuItem() noexcept;

    void detach() noexcept;                       ///< Detach every representation from its parent.

private:
    static std::unordered_set<MenuModel*> s_all;
    HNMenu *m_hnMenu;
    std::string m_title;
    std::string m_iconName;
    HNIconPixels m_iconPixels;
    bool m_iconPixelsFlat { false };
    bool m_enabled { true };
    bool m_visible { true };

    std::unique_ptr<MMenuView> m_content;
    std::unordered_map<TopbarSurface*, std::unique_ptr<TopbarItem>> m_topbarItems;
    std::unique_ptr<MenuRow> m_subMenuItem;
};

#endif // MENUMODEL_H
