#include <Menus/MenuBuilder.h>
#include <Models/MenuModel.h>
#include <Nodes/MenuRow.h>
#include <CZ/Marco/Nodes/MMenuView.h>
#include <CZ/Marco/Nodes/MMenuDivider.h>

using CZ::HNBarAPI::HNToggle;

MenuBuilder::~MenuBuilder() noexcept {}

MenuModel *MenuBuilder::newMenu(const std::string &title) noexcept
{
    auto menu { std::make_unique<MenuModel>() };
    menu->setTitle(title);
    MenuModel *raw { menu.get() };
    m_menus.push_back(std::move(menu));
    return raw;
}

MenuRow *MenuBuilder::addAction(MenuModel *menu, const std::string &text,
                                const std::string &shortcut, const std::string &icon) noexcept
{
    auto node { std::make_unique<MenuRow>(text, menu->content()) };
    if (!shortcut.empty()) node->setShortcut(shortcut);
    if (!icon.empty())     node->setIconName(icon);
    MenuRow *raw { node.get() };
    m_items.push_back(std::move(node));
    return raw;
}

void MenuBuilder::addDivider(MenuModel *menu, const std::string &title) noexcept
{
    auto node { std::make_unique<MMenuDivider>(menu->content()) };
    node->setTitle(title);
    m_items.push_back(std::move(node));
}

MenuRow *MenuBuilder::addToggle(MenuModel *menu, const std::string &text, bool checked) noexcept
{
    auto node { std::make_unique<MenuRow>(text, menu->content()) };
    node->setToggle(HNToggle::Style::Check, checked ? HNToggle::State::On : HNToggle::State::Off);
    MenuRow *raw { node.get() };
    m_items.push_back(std::move(node));
    return raw;
}

MenuModel *MenuBuilder::addSubMenu(MenuModel *parent, const std::string &title,
                                   const std::string &icon) noexcept
{
    MenuModel *child { newMenu(title) };
    child->setIconName(icon);
    child->subMenuItem()->setParent(parent->content()); // adds its row into the parent
    return child;
}
