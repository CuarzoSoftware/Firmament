#include <Surfaces/MenuSurface.h>
#include <Surfaces/TopbarSurface.h>
#include <Models/MenuModel.h>
#include <Nodes/MenuRow.h>
#include <Core/Firmament.h>
#include <Core/CZWeak.h>
#include <Core/Events/CZKeyboardKeyEvent.h>
#include <cmath>

using CZ::HNBarAPI::HNMenu;

MenuSurface::MenuSurface() noexcept
{
    setUIScale(1.f);

    onWillMap.subscribe(this, [this]{
        if (!beforeMap)
            return;
        auto cb { beforeMap };
        beforeMap = nullptr;
        cb();
    });

    // When this popup hides, close its open submenu. If it was the active
    // topbar menu (and nothing replaced it), Firmament hides the topbar item's selection outline.
    onMappedChanged.subscribe(this, [this]{
        if (mapped())
        {
            m_shownHNMenu = m_hostedHNMenu;

            // Opened with an item selected (the keyboard): its submenu waited for it (see openSubMenu())
            if (MMenuItem *item { content().activeItem() })
                activeItemChanged(item);
            return;
        }

        closeSubMenu();

        // Balances the aboutToShow() sent before it was shown. After the click that closed it, if
        // any (it waits for its activation token)
        if (m_shownHNMenu)
            GetFirm()->afterActivationTokens([menu = m_shownHNMenu]{
                if (menu)
                    menu->closed();
            });

        m_shownHNMenu.reset();
        GetFirm()->onMenuUnmapped(this);
    });
}

void MenuSurface::host(MenuModel *menu) noexcept
{
    setContent(menu ? menu->content() : nullptr);
    m_hostedHNMenu.reset(menu ? menu->hnMenu() : nullptr);

    // Swapped while still shown: the previous app menu is closed, the new one is shown
    if (mapped())
    {
        if (m_shownHNMenu && m_shownHNMenu.get() != m_hostedHNMenu.get())
            m_shownHNMenu->closed();

        m_shownHNMenu = m_hostedHNMenu;
    }
}

void MenuSurface::activeItemChanged(MMenuItem *item) noexcept
{
    // Open/close the submenu of the active item (a disabled submenu does not open).
    if (item && item->enabled() && hasSubmenu(*item))
        openSubMenu(static_cast<MenuRow*>(item));
    else
        closeSubMenu();
}

bool MenuSurface::hasSubmenu(const MMenuItem &item) const noexcept
{
    auto *row { dynamic_cast<const MenuRow*>(&item) };
    return row && row->model();
}

MMenu *MenuSurface::shownSubmenu() const noexcept
{
    return subMenu && subMenu->mapped() ? subMenu.get() : nullptr;
}

void MenuSurface::enterSubmenu(MMenuItem &item) noexcept
{
    // Its first item is selected once open: an app's submenu may wait for its app first
    openSubMenu(static_cast<MenuRow*>(&item), true);
}

void MenuSurface::leaveSubmenu() noexcept
{
    closeSubMenu();
}

void MenuSurface::moveOut(int direction, const CZKeyboardKeyEvent &event) noexcept
{
    // One menu per press: held a bit long (e.g. closing a submenu), it'd skip some
    if (!event.isRepeat)
        GetFirm()->moveActiveTopbarItem(direction, &event);
}

void MenuSurface::dismiss() noexcept
{
    GetFirm()->setActiveTopbarItem(nullptr);
}

void MenuSurface::openSubMenu(MenuRow *item, bool selectFirst) noexcept
{
    MenuModel *model { item->model() };

    // Not shown yet: once it is
    if (!model || !mapped())
        return;

    // Already showing this submenu.
    if (subMenu && &subMenu->content() == model->content())
    {
        if (selectFirst)
            subMenu->selectFirst();
        return;
    }

    // Already waiting for its app
    if (m_pendingSubMenu.get() == item)
    {
        m_pendingSelectFirst |= selectFirst;
        return;
    }

    const UInt64 request { ++m_subMenuRequest };
    m_pendingSubMenu.reset();

    // An app's menu: let the app update it first, then open it (the current submenu, if any, stays
    // open meanwhile).
    if (auto *hn { model->hnMenu() })
    {
        m_pendingSubMenu.reset(item);
        m_pendingSelectFirst = selectFirst;

        hn->aboutToShow([request, weakSelf = CZWeak<MenuSurface>(this), weakItem = CZWeak<MenuRow>(item), weakMenu = CZWeak<HNMenu>(hn)]{
            if (!weakSelf || request != weakSelf->m_subMenuRequest || !weakItem ||
                weakSelf->content().activeItem() != weakItem.get() || !weakSelf->mapped())
            {
                // Superseded (another item, or closed): balance the aboutToShow()
                if (weakMenu)
                    weakMenu->closed();
                return;
            }

            weakSelf->m_pendingSubMenu.reset();
            weakSelf->showSubMenu(weakItem.get(), weakSelf->m_pendingSelectFirst);
        });
        return;
    }

    showSubMenu(item, selectFirst);
}

void MenuSurface::showSubMenu(MenuRow *item, bool selectFirst) noexcept
{
    MenuModel *model { item->model() };

    if (!model)
        return;

    // Nothing to show (e.g. an app's empty submenu): an empty popup would just look like this menu
    // grew past its edge
    bool empty { true };

    for (AKNode *child : model->content()->children())
        if (auto *row { dynamic_cast<MenuRow*>(child) }; row && !row->hidden())
        {
            empty = false;
            break;
        }

    if (empty)
    {
        if (subMenu)
            subMenu->setMapped(false);
        subMenu.reset();
        return;
    }

    // This surface manages two child submenu surfaces (like Firmament manages the topbar menus),
    // alternating between them so the visible submenu swaps smoothly.
    if (!m_subA) m_subA = std::make_unique<MenuSurface>();
    if (!m_subB) m_subB = std::make_unique<MenuSurface>();

    MenuSurface *next { subMenu.get() == m_subA.get() ? m_subB.get() : m_subA.get() };

    prevSubMenu = subMenu;
    subMenu.reset(next);

    next->host(model);
    next->beforeMap = [this]{
        if (prevSubMenu)
            prevSubMenu->setMapped(false);
    };

    next->openToRight(this, item);

    if (selectFirst)
        next->selectFirst();
}

void MenuSurface::closeSubMenu() noexcept
{
    // Also drops a submenu waiting for its app
    m_subMenuRequest++;
    m_pendingSubMenu.reset();

    if (subMenu)
        subMenu->setMapped(false);
    subMenu.reset();
}

void MenuSurface::refreshSize() noexcept
{
    const SkISize s { minContentSize() };
    layout().setWidth(s.width());
    layout().setHeight(s.height());
}

void MenuSurface::setUIScale(float scale) noexcept
{
    content().setStyle(MenuRowStyle(scale));

    if (m_uiScale == scale)
        return;

    m_uiScale = scale;
    slot()->layout().setPadding(YGEdgeVertical, MENU_VPADDING * scale);
    slot()->layout().setPadding(YGEdgeHorizontal, MENU_HPADDING * scale);
    // On the items, not the surface: MPopup sets the surface's own minimum (its corners) on each
    // render, so a menu measured after its first render was narrower (see refreshSize())
    slot()->layout().setMinWidth(MENU_MIN_WIDTH * scale);
}

void MenuSurface::openUnder(MSurface *parent, AKNode *anchorItem, const CZInputEvent *grab, bool select) noexcept
{
    setGrab(grab);
    // Under a top bar item: that screen's scale.
    const float scale { dynamic_cast<TopbarSurface*>(parent) ? static_cast<TopbarSurface*>(parent)->uiScale() : 1.f };
    setUIScale(scale);
    setParent(parent);
    setAnchor(MPopup::Anchor::BottomLeft);
    setGravity(MPopup::Gravity::BottomRight);

    const SkIRect r { anchorItem->worldRect() };
    setAnchorRect(SkIRect::MakeXYWH(Int32(r.x() - TOPBAR_OUTLINE_PADDING * scale), 0, r.width(), Int32(std::round(TOPBAR_HEIGHT * scale))));

    refreshSize();
    setMapped(true);

    if (select)
        selectFirst();
}

void MenuSurface::openToRight(MSurface *parent, AKNode *anchorItem) noexcept
{
    // A submenu: its parent menu's scale.
    if (auto *menu { dynamic_cast<MenuSurface*>(parent) })
        setUIScale(menu->m_uiScale);

    setParent(parent);
    setAnchor(MPopup::Anchor::TopRight);
    setGravity(MPopup::Gravity::BottomRight);
    setConstraintAdjustment(MPopup::FlipX | MPopup::SlideY | MPopup::ResizeY); // Too tall: scrolls (see MMenu)
    //setOffset(0, -MENU_VPADDING);
    setAnchorRect(SkIRect::MakeXYWH(
        0, anchorItem->layout().calculatedTop(),
        anchorItem->layout().calculatedWidth(),
        anchorItem->layout().calculatedHeight()));
    refreshSize();
    setMapped(true);
}
