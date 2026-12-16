#ifndef SYSTEMMENU_H
#define SYSTEMMENU_H

#include <Menus/MenuBuilder.h>
#include <CZ/Core/CZObject.h>
#include <functional>
#include <memory>
#include <string>

namespace CZ { class MDialog; }
class MenuRow;

/**
 * @brief The menu opened by the system (Cuarzo) logo at the far left of every topbar, like the
 *        Apple menu.
 *
 * - **About This Computer**: a dialog with the system, its kernel, processor, memory and graphics.
 * - **System Settings…**: Cuarzo's settings (see Controls::openSettings()).
 * - **App Store…**: the installed software center (GNOME Software, Discover...), hidden if none.
 * - **Force Quit “<app>”…**: kills the active app (SIGKILL) once confirmed. Disabled with no app
 *   active, or if its process isn't known (X11 apps).
 * - **Sleep**, **Restart…**, **Shut Down…** (logind; the last two confirmed first).
 * - **Lock Screen** (cz-doorman-lock), **Log Out “<user>”…** (confirmed first).
 */
class SystemMenu final : public MenuBuilder, public CZ::CZObject
{
public:
    SystemMenu() noexcept;
    ~SystemMenu() noexcept;

    MenuModel *menu() const noexcept { return m_menu; }

    /// The active app changed (see Firmament): Force Quit names it. Empty: none (Desk's menus).
    void setActiveApp(const std::string &name, CZ::UInt32 pid) noexcept;

private:
    /// Asks first: @p action runs if @p button is clicked.
    void confirm(const std::string &title, const std::string &message, const std::string &button,
                 std::function<void()> action) noexcept;
    void showAbout() noexcept;

    MenuModel *m_menu {};
    MenuRow *m_forceQuit {};
    std::string m_appName;
    CZ::UInt32 m_appPid { 0 };
    std::unique_ptr<CZ::MDialog> m_dialog; // The one shown (replaced by the next)
};

#endif // SYSTEMMENU_H
