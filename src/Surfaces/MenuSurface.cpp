#include <Surfaces/MenuSurface.h>
#include <Core/CZWeak.h>
#include <Core/CZTimer.h>
#include <cmath>
#include <algorithm>
#include <Surfaces/TopbarSurface.h>
#include <Models/MenuModel.h>
#include <Nodes/MenuItemsContainer.h>
#include <Nodes/MenuItem.h>
#include <Nodes/SubMenu.h>
#include <Core/Firmament.h>
#include <Nodes/Divider.h>
#include <Core/Events/CZKeyboardKeyEvent.h>
#include <xkbcommon/xkbcommon-keysyms.h>
#include <cassert>

using CZ::HNBarAPI::HNMenu;

MenuSurface::MenuSurface() noexcept
{
    m_uiScale = 0.f;
    setUIScale(1.f);

    setKeyboardFocusable(true); // Gets the keys (see keyboardKeyEvent())
    menuItemOutline.layout().setPositionType(YGPositionTypeAbsolute);
    menuItemOutline.layout().setWidthPercent(100.f);

    onWillMap.subscribe(this, [this]{
        if (!beforeMap)
            return;
        auto cb { beforeMap };
        beforeMap = nullptr;
        cb();
    });

    // When this popup hides, drop its selection and close its open submenu. If it was the active
    // topbar menu (and nothing replaced it), Firmament hides the topbar item's selection outline.
    onMappedChanged.subscribe(this, [this]{
        if (mapped())
        {
            m_shownHNMenu = m_hostedHNMenu;
            return;
        }

        setActiveMenuItem(nullptr);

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
    MenuItemsContainer *c { menu ? menu->content() : nullptr };

    // Not if another surface took it since (they're pooled: any menu may open in any of them)
    const bool hosting { m_hostedContent && m_hostedContent->parent() == slot() };

    if (m_hostedContent.get() == c && (!c || hosting))
        return;

    // Drop the previous menu's selection outline before swapping its content out.
    setActiveMenuItem(nullptr);

    if (hosting)
        m_hostedContent->setParent(nullptr);

    m_hostedContent.reset(c);
    m_hostedHNMenu.reset(menu ? menu->hnMenu() : nullptr);

    // Swapped while still shown: the previous app menu is closed, the new one is shown
    if (mapped())
    {
        if (m_shownHNMenu && m_shownHNMenu.get() != m_hostedHNMenu.get())
            m_shownHNMenu->closed();

        m_shownHNMenu = m_hostedHNMenu;
    }

    if (c)
    {
        c->setParent(this);

        // Items add themselves while constructed (not yet MenuItems for refreshDividers()): the
        // last one's divider would stay hidden until another item is added
        c->refreshDividers();
        c->refreshShortcuts();
    }
}

void MenuSurface::setActiveMenuItem(MenuItem *item) noexcept
{
    // The item being activated keeps the selection while it blinks.
    if (item == activeMenuItem || m_activating)
        return;
    if (item) assert(item->parentWindow() == this);

    if (activeMenuItem)
        activeMenuItem->setHover(false);

    activeMenuItem = item;

    // A disabled item cannot be selected: don't mutate it (no hover) and don't place the outline
    // behind it; just hide the outline.
    if (activeMenuItem && activeMenuItem->enabled())
    {
        activeMenuItem->setHover(true);
        menuItemOutline.setOpacity(1.f); // Restore opacity when the selection moves to another item.
        menuItemOutline.insertBefore(activeMenuItem);
        // Its layout's height: the menu may not have been shown yet (selected with the keyboard)
        const SkScalar height { activeMenuItem->layout().calculatedHeight() };
        menuItemOutline.layout().setHeight(height > 0.f ? height : SkScalar(activeMenuItem->worldRect().height()));
        menuItemOutline.layout().setPosition(YGEdgeLeft, 0.f);
        menuItemOutline.layout().setPosition(YGEdgeTop, activeMenuItem->layout().calculatedTop());
        scrollToShow(*activeMenuItem); // Selected with the keyboard, maybe scrolled away
    }
    else
        menuItemOutline.setParent(nullptr);

    // Open/close the submenu associated with the active item (a disabled submenu does not open).
    if (auto *sm { dynamic_cast<SubMenu*>(item) }; sm && sm->submenu && sm->enabled())
        openSubMenu(sm);
    else
        closeSubMenu();
}

void MenuSurface::setOutlinePressed(bool pressed) noexcept
{
    menuItemOutline.setOpacity(pressed ? 0.8f : 1.f);
}

void MenuSurface::openSubMenu(SubMenu *item, bool selectFirst) noexcept
{
    MenuModel *model { item->submenu };

    if (!model)
        return;

    // Already showing this submenu.
    if (subMenu && subMenu->hostedContent() == model->content())
    {
        if (selectFirst)
            subMenu->selectFirst();
        return;
    }

    // Already waiting for its app
    if (m_pendingSubMenu.get() == item)
        return;

    const UInt64 request { ++m_subMenuRequest };
    m_pendingSubMenu.reset();

    // An app's menu: let the app update it first, then open it (the current submenu, if any, stays
    // open meanwhile).
    if (auto *hn { model->hnMenu() })
    {
        m_pendingSubMenu.reset(item);

        hn->aboutToShow([request, selectFirst, weakSelf = CZWeak<MenuSurface>(this), weakItem = CZWeak<SubMenu>(item), weakMenu = CZWeak<HNMenu>(hn)]{
            if (!weakSelf || request != weakSelf->m_subMenuRequest || !weakItem ||
                weakSelf->activeMenuItem.get() != weakItem.get() || !weakSelf->mapped())
            {
                // Superseded (another item, or closed): balance the aboutToShow()
                if (weakMenu)
                    weakMenu->closed();
                return;
            }

            weakSelf->m_pendingSubMenu.reset();
            weakSelf->showSubMenu(weakItem.get(), selectFirst);
        });
        return;
    }

    showSubMenu(item, selectFirst);
}

void MenuSurface::showSubMenu(SubMenu *item, bool selectFirst) noexcept
{
    MenuModel *model { item->submenu };

    if (!model)
        return;

    // Nothing to show (e.g. an app's empty submenu): an empty popup would just look like this menu
    // grew past its edge
    bool empty { true };

    if (auto *content { model->content() })
        for (AKNode *child : content->children())
            if (auto *i { dynamic_cast<MenuItem*>(child) }; i && i->visible() && !dynamic_cast<Divider*>(i))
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
    if (m_hostedContent)
        m_hostedContent->setUIScale(scale);

    if (m_uiScale == scale)
        return;

    m_uiScale = scale;
    slot()->layout().setPadding(YGEdgeVertical, MENU_VPADDING * scale);
    slot()->layout().setPadding(YGEdgeHorizontal, MENU_HPADDING * scale);
    // On the items, not the surface: MPopup sets the surface's own minimum (its corners) on each
    // render, so a menu measured after its first render was narrower (see refreshSize())
    slot()->layout().setMinWidth(275 * scale);
    menuItemOutline.setBorderRadius(CZBorderRadius::Make(Int32(std::round(4 * scale))));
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
    setKeyboardFocus(true);

    if (select)
        selectFirst();
}

std::vector<MenuItem*> MenuSurface::selectableItems() const noexcept
{
    std::vector<MenuItem*> items;

    if (!m_hostedContent)
        return items;

    for (AKNode *child : m_hostedContent->children())
    {
        auto *item { dynamic_cast<MenuItem*>(child) };

        if (item && item->visible() && item->enabled() && !dynamic_cast<Divider*>(item))
            items.push_back(item);
    }

    return items;
}

void MenuSurface::selectFirst() noexcept
{
    const auto items { selectableItems() };

    if (!items.empty())
        setActiveMenuItem(items.front());
}

void MenuSurface::keyboardKeyEvent(const CZKeyboardKeyEvent &e)
{
    MMenu::keyboardKeyEvent(e);

    if (!e.isPressed || m_activating)
        return;

    // The keys go to the deepest menu with a selection (submenus get them through this one)
    MenuSurface *parentMenu { nullptr };
    MenuSurface *menu { this };

    while (menu->subMenu && menu->subMenu->mapped() && menu->subMenu->activeMenuItem && !menu->subMenu->m_activating)
    {
        parentMenu = menu;
        menu = menu->subMenu.get();
    }

    if (menu->m_activating)
        return;

    MenuItem *active { menu->activeMenuItem.get() };
    auto *subMenuItem { dynamic_cast<SubMenu*>(active) };
    const bool hasSubMenu { subMenuItem && subMenuItem->submenu && subMenuItem->enabled() };

    // Into the selected item's submenu, its first item selected (once open: an app's submenu may
    // wait for its app first)
    const auto enterSubMenu = [menu, subMenuItem]{
        menu->openSubMenu(subMenuItem, true);
    };

    // Back from a submenu to its item
    const auto leaveSubMenu = [parentMenu]{
        parentMenu->closeSubMenu();
    };

    switch (e.symbol)
    {
    case XKB_KEY_Down:
    case XKB_KEY_KP_Down:
    case XKB_KEY_Up:
    case XKB_KEY_KP_Up:
    {
        const auto items { menu->selectableItems() };

        if (items.empty())
            break;

        const bool down { e.symbol == XKB_KEY_Down || e.symbol == XKB_KEY_KP_Down };
        const auto it { std::find(items.begin(), items.end(), active) };
        size_t i;

        if (it == items.end())
            i = down ? 0 : items.size() - 1;
        else
            i = (size_t(it - items.begin()) + (down ? 1 : items.size() - 1)) % items.size();

        menu->setActiveMenuItem(items[i]);
        break;
    }
    case XKB_KEY_Right:
    case XKB_KEY_KP_Right:
        if (hasSubMenu)
            enterSubMenu();
        else
            GetFirm()->moveActiveTopbarItem(1, &e);
        break;
    case XKB_KEY_Left:
    case XKB_KEY_KP_Left:
        if (parentMenu)
            leaveSubMenu();
        else
            GetFirm()->moveActiveTopbarItem(-1, &e);
        break;
    case XKB_KEY_Return:
    case XKB_KEY_KP_Enter:
    case XKB_KEY_space:
        if (hasSubMenu)
            enterSubMenu();
        else if (active && active->enabled() && !dynamic_cast<Divider*>(active))
            Activate(*active);
        break;
    case XKB_KEY_Escape:
        if (parentMenu)
            leaveSubMenu();
        else
            GetFirm()->setActiveTopbarItem(nullptr);
        break;
    case XKB_KEY_Home:
    case XKB_KEY_KP_Home:
        menu->selectFirst();
        break;
    case XKB_KEY_End:
    case XKB_KEY_KP_End:
        if (const auto items { menu->selectableItems() }; !items.empty())
            menu->setActiveMenuItem(items.back());
        break;
    default:
        break;
    }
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

void MenuSurface::Activate(MenuItem &item) noexcept
{
    auto *menu { dynamic_cast<MenuSurface*>(item.parentWindow()) };

    const auto run = [](MenuItem *i) {
        if (i->onClicked)
            i->onClicked();

        // Dismiss the whole menu chain after activating the item.
        GetFirm()->setActiveTopbarItem(nullptr);
    };

    if (!menu)
    {
        run(&item);
        return;
    }

    if (menu->m_activating)
        return;

    menu->m_activating = true;

    // The highlight blinks once (off, on, like macOS), then the click.
    static constexpr UInt32 StepMs { 70 };
    static constexpr int Steps { 2 };

    for (int i = 1; i <= Steps; i++)
    {
        CZTimer::OneShot(StepMs * i, [run, weakMenu = CZWeak<MenuSurface>(menu), weakItem = CZWeak<MenuItem>(&item), on = i % 2 == 0, last = i == Steps](CZTimer *) {
            if (!weakMenu || !weakItem)
            {
                if (weakMenu && last)
                    weakMenu->m_activating = false;
                return;
            }

            weakMenu->menuItemOutline.setOpacity(on ? 1.f : 0.f);
            weakItem->setHover(on);

            if (!last)
                return;

            weakMenu->m_activating = false;
            run(weakItem.get());
        });
    }
}
