#include <Menus/SystemMenu.h>
#include <Nodes/MenuRow.h>
#include <Models/MenuModel.h>
#include <CZ/Marco/MApp.h>
#include <Core/Firmament.h>
#include <Core/Controls.h>
#include <Core/Log.h>
#include <CZ/Marco/Roles/MDialog.h>
#include <CZ/AK/AKTheme.h>
#include <CZ/XDG/XDGKit.h>
#include <CZ/XDG/XDGDesktopEntry.h>
#include <CZ/XDG/XDGGPU.h>
#include <sys/utsname.h>
#include <sys/types.h>
#include <signal.h>
#include <unistd.h>
#include <pwd.h>
#include <format>
#include <fstream>

using namespace CZ;

// The user's full name (else their login name)
static std::string UserName() noexcept
{
    const passwd *pw { getpwuid(getuid()) };

    if (!pw)
        return {};

    std::string gecos { pw->pw_gecos ? pw->pw_gecos : "" };
    gecos = gecos.substr(0, gecos.find(','));
    return gecos.empty() ? (pw->pw_name ? pw->pw_name : "") : gecos;
}

// The installed software center, if any
static std::shared_ptr<const XDGDesktopEntry> SoftwareCenter() noexcept
{
    for (const char *id : { "org.gnome.Software", "org.kde.discover", "io.elementary.appcenter", "io.github.kolunmi.Bazaar" })
        if (auto entry { GetFirm()->xdgkit->desktopEntry(id) })
            return entry;

    return {};
}

static Controls *Ctl() noexcept { return GetFirm()->controls.get(); }

SystemMenu::SystemMenu() noexcept
{
    m_menu = newMenu();

    addAction(m_menu, "About This Computer")->onClicked = [this]{ showAbout(); };

    addDivider(m_menu);
    addAction(m_menu, "System Settings…")->onClicked = []{ Ctl()->openSettings(); };

    auto *store { addAction(m_menu, "App Store…") };
    store->onClicked = []{
        if (auto entry { SoftwareCenter() })
            MApp::Get()->requestActivationToken([entry](const std::string &token){ entry->launch(entry->exec, {}, nullptr, token); });
    };
    store->setHidden(!SoftwareCenter());

    addDivider(m_menu);
    m_forceQuit = addAction(m_menu, "Force Quit…");
    m_forceQuit->onClicked = [this]{
        const UInt32 pid { m_appPid };
        const std::string name { m_appName };

        if (pid == 0)
            return;

        confirm(std::format("Force “{}” to quit?", name), "You will lose any unsaved changes.", "Force Quit", [pid, name]{
            Log(CZInfo, CZLN, "Force quitting {} (pid {})", name, pid);
            ::kill(pid_t(pid), SIGKILL);
        });
    };
    setActiveApp({}, 0);

    addDivider(m_menu);
    addAction(m_menu, "Sleep")->onClicked = []{ Ctl()->suspend(); };
    addAction(m_menu, "Restart…")->onClicked = [this]{
        confirm("Are you sure you want to restart your computer now?", "Apps that are open will be closed.", "Restart",
                []{ Ctl()->restart(); });
    };
    addAction(m_menu, "Shut Down…")->onClicked = [this]{
        confirm("Are you sure you want to shut down your computer now?", "Apps that are open will be closed.", "Shut Down",
                []{ Ctl()->powerOff(); });
    };

    addDivider(m_menu);
    addAction(m_menu, "Lock Screen")->onClicked = []{ Ctl()->lock(); };

    const std::string user { UserName() };
    addAction(m_menu, user.empty() ? "Log Out…" : std::format("Log Out “{}”…", user))->onClicked = [this]{
        confirm("Are you sure you want to log out?", "Apps that are open will be closed.", "Log Out",
                []{ Ctl()->logOut(); });
    };
}

SystemMenu::~SystemMenu() noexcept = default;

void SystemMenu::setActiveApp(const std::string &name, UInt32 pid) noexcept
{
    // Not Firmament itself, nor apps whose process isn't known (e.g. X11 ones: shared by all of them)
    m_appName = name;
    m_appPid = pid == UInt32(getpid()) ? 0 : pid;

    if (!m_forceQuit)
        return;

    m_forceQuit->setText(m_appPid && !name.empty() ? std::format("Force Quit “{}”…", name) : "Force Quit…");
    m_forceQuit->setEnabled(m_appPid != 0 && !name.empty());
}

void SystemMenu::confirm(const std::string &title, const std::string &message, const std::string &button,
                         std::function<void()> action) noexcept
{
    m_dialog = std::make_unique<MDialog>(title, message);
    m_dialog->setIcon("warning", AKTheme::SystemOrange);
    m_dialog->addButton("Cancel", MDialog::Role::Cancel);
    m_dialog->addButton(button, MDialog::Role::Default, [action]{ action(); return true; });
    m_dialog->setMapped(true);
    m_dialog->activate();
}

void SystemMenu::showAbout() noexcept
{
    // The system's name (os-release), its kernel, processor, memory and graphics cards
    std::string os { "Linux" }, cpu, memory;

    for (const char *file : { "/etc/os-release", "/usr/lib/os-release" })
    {
        std::ifstream in { file };

        for (std::string line; std::getline(in, line);)
            if (line.starts_with("PRETTY_NAME="))
            {
                os = line.substr(12);

                if (os.size() >= 2 && os.front() == '"' && os.back() == '"')
                    os = os.substr(1, os.size() - 2);
            }

        if (in.is_open())
            break;
    }

    utsname uts {};
    const std::string kernel { uname(&uts) == 0 ? std::string(uts.release) : std::string {} };

    {
        std::ifstream in { "/proc/cpuinfo" };
        size_t cores { 0 };

        for (std::string line; std::getline(in, line);)
            if (line.starts_with("model name"))
            {
                cores++;

                if (cpu.empty() && line.find(':') != std::string::npos)
                    cpu = line.substr(line.find(':') + 2);
            }

        if (cores > 1)
            cpu += std::format(" ({} threads)", cores);
    }

    {
        std::ifstream in { "/proc/meminfo" };

        for (std::string line; std::getline(in, line);)
            if (line.starts_with("MemTotal:"))
            {
                const double kib { std::stod(line.substr(9)) };
                memory = std::format("{:.0f} GB", kib / 1024.0 / 1024.0);
                break;
            }
    }

    std::string graphics;

    for (const XDGGPU &gpu : XDGGPU::List())
        graphics += (graphics.empty() ? "" : "\n") + gpu.name;

    std::string message { "Kernel: Linux " + kernel };

    if (!cpu.empty())
        message += "\nProcessor: " + cpu;

    if (!memory.empty())
        message += "\nMemory: " + memory;

    if (!graphics.empty())
        message += "\nGraphics: " + graphics;

    m_dialog = std::make_unique<MDialog>(os, message);
    m_dialog->setIcon("computer", AKTheme::SystemBlue);
    m_dialog->addButton("OK", MDialog::Role::Default);
    m_dialog->setMapped(true);
    m_dialog->activate();
}
