#ifndef FORCEQUITWINDOW_H
#define FORCEQUITWINDOW_H

#include <Core/Types.h>
#include <CZ/Marco/Roles/MPanelWindow.h>
#include <CZ/AK/Nodes/AKButton.h>
#include <CZ/AK/Nodes/AKContainer.h>
#include <CZ/AK/Nodes/AKRoundSolidColor.h>
#include <CZ/AK/Nodes/AKSelectableList.h>
#include <CZ/AK/Nodes/AKText.h>
#include <CZ/Core/CZTimer.h>
#include <memory>
#include <string>
#include <vector>

namespace CZ { class CZBus; class MDialog; }
struct sd_bus_message;
struct sd_bus_slot;

/**
 * @brief The Force Quit Applications window, like macOS's: the open apps, to kill the ones that
 *        don't respond. Opened from the system menu or with ⌥⌘Esc (a Crystals shortcut).
 *
 * [title bar: the close button, "Force Quit Applications"]
 * [what it's for]
 * [the apps: icon, name and, in red, whether it isn't responding]
 * [the shortcut                                      Force Quit]
 *
 * The apps are those with windows, by name and Desk last, asked to Crystals every second while it's
 * shown (see its ShellBus::Apps()). Several can be selected (Ctrl, Shift). They're killed (SIGKILL,
 * every process with windows of the app) once confirmed. Desk is relaunched: its service starts it again.
 *
 * X11 apps aren't listed: their processes aren't known.
 *
 * Return quits the ones selected, Escape closes the window.
 */
class ForceQuitWindow final : public CZ::MPanelWindow
{
public:
    ForceQuitWindow() noexcept;
    ~ForceQuitWindow() noexcept;

    /// Shows it (brings it forward if it's behind) with the app of the process @p pid selected (0: none).
    void show(CZ::UInt32 pid) noexcept;

    /// Its app id: the dock doesn't show it (see Shelf::FirmamentAppId).
    static constexpr const char *AppId { "org.cuarzo.Firmament" };

    static constexpr CZ::Int32 Width      { 380 };
    static constexpr CZ::Int32 Height     { 400 };
    static constexpr CZ::UInt32 RefreshMs { 1000 };

protected:
    void keyboardKeyEvent(const CZ::CZKeyboardKeyEvent &e) override;

private:
    struct App
    {
        std::string id; ///< Its desktop entry's, else its windows' app id
        std::string name;
        std::vector<CZ::UInt32> pids;
        bool responding { true };

        bool operator==(const App &) const = default;
    };

    void refresh() noexcept;
    void refreshed(sd_bus_message *reply) noexcept;
    void present() noexcept;
    void setApps(std::vector<App> apps) noexcept;
    void updateButton() noexcept;
    void confirm() noexcept;
    void quit(const std::vector<std::string> &ids) noexcept;

    CZ::AKContainer m_body { YGFlexDirectionColumn, false, this };
    CZ::AKText m_message { "", &m_body };
    CZ::AKRoundSolidColor m_card { 0, CZ::CZBorderRadius::Make(6), &m_body };
    CZ::AKSelectableList m_list { &m_card };
    CZ::AKText m_status { "", &m_card }; // Instead of the apps
    CZ::AKContainer m_footer { YGFlexDirectionRow, false, &m_body };
    CZ::AKText m_hint { "", &m_footer };
    CZ::AKButton m_quit { "Force Quit", &m_footer };

    std::vector<App> m_apps;
    CZ::UInt32 m_selectPid { 0 }; // Of the app to select once the list arrives
    bool m_showing { false };     // Shown once the list arrives
    CZ::CZTimer m_timer;
    std::shared_ptr<CZ::CZBus> m_bus;
    sd_bus_slot *m_call {};
    std::unique_ptr<CZ::MDialog> m_dialog;
};

#endif // FORCEQUITWINDOW_H
