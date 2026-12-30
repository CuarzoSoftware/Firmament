#ifndef FIRMAMENT_H
#define FIRMAMENT_H

#include <Core/Types.h>
#include <Core/Assets.h>
#include <CZ/Services/Services.h>
#include <XDG/XDGKit.h>
#include <Marco/MApp.h>
#include <Heaven/Bar/HNBar.h>
#include <Heaven/Bar/HNClient.h>
#include <Core/CZTimer.h>
#include <chrono>
#include <functional>
#include <vector>
#include <memory>
#include <unordered_map>

struct sd_bus_slot;
namespace CZ { class CZBus; }

using namespace CZ;
using namespace CZ::HNBarAPI;

/**
 * @brief The Firmament global menu app.
 *
 * Owns the Marco app, the XDG kit, the Heaven bar and the shared assets, and drives the whole UI:
 *  - one TopbarSurface per screen,
 *  - a model layer (TopbarModel/MenuModel) mirroring the Heaven objects,
 *  - built-in "Desk" and system menus so the bar is fully functional with no client connected.
 *
 * The topbar shows an "active source" (a TopbarModel): the active client's menu bar, or the Desk
 * defaults when no client is active.
 */
class Firmament final : public CZObject
{
public:
    Firmament() noexcept;
    ~Firmament() noexcept;

    std::shared_ptr<MApp> marco;
    std::shared_ptr<XDGKit> xdgkit;
    std::shared_ptr<HNBar> heaven;

    Assets assets;
    std::unique_ptr<SystemMenu> systemMenu;
    std::unique_ptr<DeskMenus> deskMenus;
    std::unique_ptr<AppMenu> appMenu;
    std::unique_ptr<NativeMenus> nativeMenus;

    /// The active Heaven client, or nullptr if none or it can't handle About, Settings and Quit (its
    /// menus come from DBusMenu, see HNClient::isSynthetic()).
    HNClient *activeHeavenClient() const noexcept;

    /// GTK (org.gtk.Actions) and .desktop actions of the active app when it isn't a registered
    /// Heaven client (tracked from the app id reported by the compositor).
    std::unique_ptr<AppActions> appActions;

    /// Opens @p item's popup under it (nullptr closes the open topbar menu).
    /**
     * Opens @p item's menu (nullptr closes it), grabbing the keyboard with @p grab (the pointer's
     * last button event if not set). @p selectFirst: opened with the keyboard.
     */
    void setActiveTopbarItem(TopbarItem *item = nullptr, const CZInputEvent *grab = nullptr, bool selectFirst = false) noexcept;

    /**
     * @brief Asks the compositor for an xdg-activation token tied to the user's latest click or key
     *        press on Firmament, and calls @p done with it (an empty string if it can't).
     *
     * Passed along with the clicks forwarded to apps (see HNObject::click()), so the window an app
     * opens or raises in response gets focused: the compositor would refuse it otherwise, since
     * the input went to the bar. Ask while the menu is still mapped (the compositor checks that
     * the event went to us). @p done may run later (one roundtrip), or right away on failure.
     */
    void requestActivationToken(std::function<void(const std::string &token)> done) noexcept;

    /**
     * @brief Runs @p fn once every requestActivationToken() in progress is done (right away if none).
     *
     * The clicks forwarded to apps wait for their token, while their menus close right away: telling
     * the app its menu closed (HNMenu::closed()) through here keeps the click first, so an app that
     * clears a menu when it closes still gets the click on its item.
     */
    void afterActivationTokens(std::function<void()> fn) noexcept;

    /// The keyboard: opens the next (@p direction 1) or previous (-1) menu of the bar.
    void moveActiveTopbarItem(int direction, const CZInputEvent *grab) noexcept;
    CZWeak<TopbarItem> activeTopbarItem;

    /**
     * @brief Whether @p item's menu is open, or was closed just now (the compositor may dismiss it
     *        on the press of a click on its item before the item sees the press).
     */
    bool topbarMenuOpenOrJustClosed(const TopbarItem *item) const noexcept;

    /// Size of the bar and its menus on every screen (1 = normal, ×1.2 by default, see TOPBAR_SCALES).
    float uiScale() const noexcept { return m_uiScale; }

    /// Resizes the bar and menus on every screen and saves the choice in
    /// `$XDG_CONFIG_HOME/cz-firmament/firmament.conf` (read by Desk too, to keep its icons clear of
    /// the bar). Also through D-Bus: org.cuarzo.Firmament.SetBarScale(d) (e.g. by Settings), see
    /// initBus(). Values not in TOPBAR_SCALES are rounded to the closest one.
    void setUIScale(float scale) noexcept;

    /// Gazette (the notifications daemon), for the bars' notifications button.
    std::shared_ptr<SVNotificationsClient> notifications;

    /// Network, volume and battery shown by the bars' indicators.
    std::shared_ptr<SVStatus> status;

    /// Low and critical battery notifications.
    std::unique_ptr<BatteryAlerts> batteryAlerts;

    /// Whether Crystals is recording the screen: the bars show a stop button then (like macOS's menu
    /// bar), see initBus().
    bool recording { false };

    /// Stops the screen recording (org.cuarzo.Crystals.Screenshot.StopRecording()).
    void stopRecording() noexcept;

    /// Opens the control panel under @p topbar's indicators, or closes it if already open there.
    /// @p grab: the press that opened it (keyboard focus while open, e.g. typing a Wi-Fi password).
    void toggleControlPanel(TopbarSurface *topbar, const CZInputEvent *grab = nullptr) noexcept;
    void closeControlPanel() noexcept;
    std::unique_ptr<ControlPanel> controlPanel;
    UInt32 m_controlPanelClosedMs { 0 }; // When it was last hidden

    /// Radios, lights, appearance and session actions (the control panel's controls).
    std::unique_ptr<Controls> controls;

    /// Refreshes the clock on every top bar.
    void updateClock() noexcept;

    /// Fills @p surface's menusArea with the active source's per-screen topbar items.
    void renderTopbar(TopbarSurface *surface) noexcept;

    /// Logs (CZDebug) the current client name (or the built-in topbar name) and its whole
    /// topbar -> menus -> items tree as an indented hierarchy. Debugging aid.
    void logMenuHierarchy() noexcept;

    /// Called by a MenuSurface when it unmaps. If it was the active topbar menu (and nothing is
    /// replacing it), the topbar selection outline is hidden across all screens.
    void onMenuUnmapped(MenuSurface *menu) noexcept;

private:
    void hideTopbarOutline() noexcept;
    void scheduleClock() noexcept;
    void loadSettings() noexcept;
    void saveSettings() noexcept;
    float m_uiScale { TOPBAR_DEFAULT_SCALE };

    /// org.cuarzo.Firmament at /org/cuarzo/Firmament (user bus): SetBarScale(d), GetBarScale() → d,
    /// ShowForceQuit() (⌥⌘Esc, from Crystals: see ForceQuitWindow).
    /// Also follows Crystals' screen recordings (org.cuarzo.Crystals.Screenshot: IsRecording(),
    /// RecordingChanged(b)).
    void initBus() noexcept;
    void setRecording(bool recording) noexcept;
    std::shared_ptr<CZBus> m_bus;
    sd_bus_slot *m_busSlot {};
    sd_bus_slot *m_recordingSlot {};
    std::unique_ptr<CZTimer> m_clockTimer;

    void initScreens() noexcept;
    void onScreenPlugged(MScreen &screen) noexcept;
    void onScreenUnplugged(MScreen &screen) noexcept;
    void initHeaven() noexcept;

    /// Opens @p item's menu right away (see setActiveTopbarItem(), which may first wait for the app).
    void openTopbarMenu(TopbarItem *item, const CZInputEvent *grab, bool selectFirst) noexcept;

    UInt32 m_activationTokenRequests { 0 };
    std::vector<std::function<void()>> m_afterActivationTokens;

    /// Incremented by every topbar menu request, so an app's late answer to an older one is ignored.
    UInt64 m_topbarMenuRequest { 0 };
    /// The topbar item whose menu waits for its app (HNMenu::aboutToShow()), if any.
    CZWeak<TopbarItem> m_pendingTopbarItem;

    void setActiveSource(TopbarModel *source) noexcept;
    void renderAllTopbars() noexcept;
    void reRenderIfActive(HNObject *container) noexcept;
    void updateActiveClient() noexcept;

    /**
     * A stand-in for the menu bar of an app that just disconnected (e.g. it quit with its last
     * window): only the titles of its top-level menus, which open nothing. It's shown until the
     * compositor names the next active app, at most GHOST_TOPBAR_MS, so the bar doesn't flash the
     * native or Desk menus in between (see updateActiveClient()).
     */
    void startGhost() noexcept;
    void endGhost() noexcept;
    bool m_ghost { false };
    std::vector<std::string> m_ghostTitles;
    std::unordered_map<TopbarSurface*, std::vector<std::unique_ptr<TopbarItem>>> m_ghostItems;
    std::unique_ptr<CZTimer> m_ghostTimer;

    /// The Heaven client whose menu bar is shown, and the compositor's identity of the active app
    /// (pid, app id, name) at that time: if the client goes away while that identity stays, it's a
    /// disconnection, not a switch made by the compositor.
    CZWeak<HNClient> m_shownClient;
    UInt32 m_shownPid { 0 };
    std::string m_shownAppId, m_shownAppName;

    void onObjectCreated(HNObject *o) noexcept;
    void onObjectDestroyed(HNObject *o) noexcept;
    void insertChild(HNObject *parent, HNObject *child, HNObject *before) noexcept;
    void detachObject(HNObject *o) noexcept;

    TopbarModel *m_activeSource {};

    // The two pooled topbar-menu surfaces (lazy), and which is open / being replaced. A menu's
    // content is reparented into one of these when its topbar item is activated.
    std::unique_ptr<MenuSurface> m_menuA, m_menuB;
    CZWeak<MenuSurface> m_activeMenu, m_prevMenu;
    CZWeak<TopbarItem> m_closedTopbarItem; // Whose menu was dismissed last, and when (see topbarMenuOpenOrJustClosed())
    std::chrono::steady_clock::time_point m_closedTopbarTime;
};

#endif // FIRMAMENT_H
