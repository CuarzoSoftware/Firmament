#ifndef TYPES_H
#define TYPES_H

#include <string>

constexpr float TOPBAR_HEIGHT { 24.f };
constexpr int TOPBAR_WINDOW_GAP { 1 }; // Reserved below the bar (exclusive zone), not drawn: a gap above windows
constexpr float TOPBAR_ICON_SIZE { 14.f };
constexpr float TOPBAR_BADGE_SIZE { 6.f };   // The red dot over an icon (see TopbarItem::setBadge())
constexpr float TOPBAR_BADGE_GAP { 1.5f };  // Cut out of the icon around it
constexpr float TOPBAR_FONT_SIZE { 12.f };
constexpr float TOPBAR_ITEM_PADDING { 10.f };
constexpr float TOPBAR_OUTLINE_PADDING { (TOPBAR_ITEM_PADDING + 1) * 0.5f };

// The bar and its menus can be enlarged from the size menu at the right end of the bar (e.g. for
// very wide screens). Every size above/below is multiplied by Firmament::uiScale().
constexpr float TOPBAR_SCALES[] { 1.f, 1.1f, 1.2f, 1.3f, 1.4f, 1.5f, 1.75f, 2.f };
constexpr float TOPBAR_MAX_SCALE { 2.f };
/// The longest a disconnected app's menu titles stay in the bar, waiting for the next active app
/// (see Firmament::startGhost())
constexpr unsigned GHOST_TOPBAR_MS { 250 };
constexpr float TOPBAR_DEFAULT_SCALE { 1.2f }; // Until one is chosen (see Firmament::setUIScale())
constexpr float TOPBAR_SIDE_PADDING { 12.f };

constexpr float MENU_MIN_WIDTH { 275.f };      // with the padding of the item column
constexpr float MENU_VPADDING { 5.f };   // top/bottom padding of the item column
constexpr float MENU_HPADDING { 5.f };   // left/right padding of the item column
constexpr float MENU_ICON_SIZE { 16.f };

constexpr float ITEM_FONT_SIZE { 12.f };


// Core
class Firmament;
class Assets;
class ControlPanel;
class BatteryAlerts;
class Controls;
class ForceQuitWindow;

// Surfaces — custom Marco surfaces.
class TopbarSurface;
class MenuSurface;

// Nodes — custom AK widgets.
class TopbarItem;
class MenuRow;

// Models — app-side models stored in HNObject::userData (only topbars and menus need one).
class TopbarModel;
class MenuModel;

// Menus — built-in (non-Heaven) menu definitions.
class MenuBuilder;
class SystemMenu;
class DeskMenus;
class AppMenu;
class NativeMenus;

// Apps — information about unregistered (non-Heaven) apps.
class AppActions;

Firmament *GetFirm() noexcept;

/// @p text with at most @p maxChars characters: longer ones are cut, with an ellipsis.
std::string ShortText(const std::string &text, size_t maxChars) noexcept;

#endif // TYPES_H
