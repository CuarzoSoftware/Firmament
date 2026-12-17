#ifndef TOPBARSURFACE_H
#define TOPBARSURFACE_H

#include <Nodes/TopbarItem.h>
#include <Nodes/StatusIcon.h>
#include <Marco/Roles/MLayerSurface.h>
#include <Marco/Nodes/MVibrancyView.h>
#include <AK/Nodes/AKRoundSolidColor.h>
#include <AK/Nodes/AKContainer.h>
#include <AK/Nodes/AKText.h>
#include <Core/Types.h>

using namespace CZ;

/**
 * @brief The global menu bar, one per screen.
 *
 * Layout: the system logo and the active app title on the left, and the active menu bar's items in
 * menusArea (filled by Firmament from the active source — a client's topbar or the Desk defaults).
 * An absolute rounded outline slides under the currently selected topbar item.
 */
class TopbarSurface final : public MLayerSurface
{
public:
    TopbarSurface(MScreen &screen) noexcept;

    /// Places the selection outline under @p item (a menu's item, or the indicators), nullptr hides it.
    void setActiveItem(AKNode *item = nullptr) noexcept;

    /// The bar's UI scale (see Firmament::uiScale()).
    float uiScale() const noexcept { return m_uiScale; }

    /// Resizes the bar and its items for Firmament::uiScale().
    void updateUIScale() noexcept;

    /// Shows Firmament's current status (SVStatus) in the indicators.
    void updateStatus() noexcept;

    /// Shows the notifications button if Gazette is running, its icon (Do Not Disturb), a red dot if
    /// some notifications were never seen, and whether its center is shown (outlined, on this bar's
    /// screen).
    void updateNotifications() noexcept;

    /// Shows the stop button while the screen is recorded (see Firmament::recording).
    void updateRecording() noexcept;

    MVibrancyView vibrancy { this };
    TopbarItem logo { &vibrancy };     ///< Opens the system menu.
    TopbarItem appTitle { &vibrancy };  ///< Active application name (bold), opens its menu (see AppMenu).
    AKContainer menusArea { YGFlexDirectionRow, false, &vibrancy };
    AKRoundSolidColor outline { 0, CZBorderRadius::Make(4), &vibrancy }; ///< AKTheme::ControlHoverFill
    AKContainer spacer { YGFlexDirectionRow, false, &vibrancy };
    TopbarItem recordingItem { &vibrancy }; ///< Stops the screen recording, shown meanwhile (like macOS's)
    AKContainer indicators { YGFlexDirectionRow, false, &vibrancy }; ///< Status icons, before the clock
    StatusIcon network { &indicators }; ///< Wi-Fi signal / wired / offline (see SVStatus)
    StatusIcon volume { &indicators };  ///< Output volume
    StatusIcon battery { &indicators }; ///< Battery level and charging state
    AKText clock { "", &vibrancy };    ///< Date and time (see CZDate::ClockText())
    TopbarItem notificationsItem { &vibrancy }; ///< Toggles the notification center (Gazette), right corner

    void pointerButtonEvent(const CZPointerButtonEvent &e) override;

private:
    MScreen &m_screen;
    float m_uiScale { 0.f };
    std::string m_notificationsIcon;
};

#endif // TOPBARSURFACE_H
