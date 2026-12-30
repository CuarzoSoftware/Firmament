#ifndef SYSTEMMENU_H
#define SYSTEMMENU_H

#include <Menus/MenuBuilder.h>
#include <CZ/Core/CZObject.h>
#include <functional>
#include <memory>
#include <string>

namespace CZ { class MDialog; }
class ForceQuitWindow;

/**
 * @brief The menu opened by the system (Cuarzo) logo at the far left of every topbar, like the
 *        Apple menu.
 *
 * - **About This Computer**: a dialog with the system, its kernel, processor, memory and graphics.
 * - **System Settings…**: Cuarzo's settings (see Controls::openSettings()).
 * - **App Store…**: the installed software center (GNOME Software, Discover...), hidden if none.
 * - **Force Quit…** (⌥⌘Esc): the open apps, to kill the ones that don't respond (see ForceQuitWindow).
 * - **Sleep**, **Restart…**, **Shut Down…** (logind; the last two confirmed first).
 * - **Lock Screen** (cz-doorman-lock), **Log Out “<user>”…** (confirmed first).
 */
class SystemMenu final : public MenuBuilder, public CZ::CZObject
{
public:
    SystemMenu() noexcept;
    ~SystemMenu() noexcept;

    MenuModel *menu() const noexcept { return m_menu; }

    /// The active app changed (see Firmament): the one selected when Force Quit opens. 0: none, or unknown.
    void setActiveApp(CZ::UInt32 pid) noexcept { m_appPid = pid; }

    /// Shows the Force Quit window (also ⌥⌘Esc, see Firmament's D-Bus methods).
    void showForceQuit() noexcept;

private:
    /// Asks first: @p action runs if @p button is clicked.
    void confirm(const std::string &title, const std::string &message, const std::string &button,
                 std::function<void()> action) noexcept;
    void showAbout() noexcept;

    MenuModel *m_menu {};
    CZ::UInt32 m_appPid { 0 };
    std::unique_ptr<CZ::MDialog> m_dialog; // The one shown (replaced by the next)
    std::unique_ptr<ForceQuitWindow> m_forceQuit; // Created the first time
};

#endif // SYSTEMMENU_H
