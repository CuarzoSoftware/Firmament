#include <Windows/ForceQuitWindow.h>
#include <Core/Firmament.h>
#include <Core/Log.h>
#include <CZ/AK/AKTheme.h>
#include <CZ/AK/Nodes/AKImageFrame.h>
#include <CZ/AssetBroker/ABCore.h>
#include <CZ/Core/CZBus.h>
#include <CZ/Core/CZKeymap.h>
#include <CZ/Core/Events/CZKeyboardKeyEvent.h>
#include <CZ/Marco/Roles/MDialog.h>
#include <CZ/XDG/XDGDesktopEntry.h>
#include <CZ/XDG/XDGKit.h>
#include <linux/input-event-codes.h>
#include <systemd/sd-bus.h>
#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <format>
#include <strings.h>
#include <unistd.h>

using namespace CZ;

static constexpr const char *DeskAppId { "org.cuarzo.Desk" };
static constexpr SkScalar Padding { 20.f };

// The list's: translucent, the window's blur shows through
static const CZAdaptiveColor CardColor { 0x80FFFFFF, 0x40000000 };

namespace
{
/// An app of the list.
class AppRow final : public AKContainer
{
public:
    static constexpr SkScalar Height { 28.f };

    AppRow() noexcept : AKContainer(YGFlexDirectionRow)
    {
        layout().setHeight(Height);
        m_fill.setPassive();
        m_fill.layout().setFlex(1.f);
        m_fill.layout().setFlexDirection(YGFlexDirectionRow);
        m_fill.layout().setAlignItems(YGAlignCenter);
        m_fill.layout().setPadding(YGEdgeHorizontal, 6.f);
        m_fill.layout().setGap(YGGutterColumn, 8.f);
        m_icon.setPassive();
        m_icon.setSizeMode(AKImageFrame::SizeMode::Contain);
        m_icon.layout().setWidth(20.f);
        m_icon.layout().setHeight(20.f);
        m_icon.layout().setFlexShrink(0.f);

        for (AKText *text : { &m_name, &m_state })
        {
            text->setPassive();
            text->setFontSize(13.f);
        }

        m_name.setTruncates(true);
        m_name.layout().setFlexShrink(1.f);
        m_name.layout().setMinWidth(0.f);
        m_state.layout().setFlexShrink(0.f);
        m_state.layout().setMargin(YGEdgeLeft, -4.f);
        m_state.setText("(Not Responding)");
    }

    void show(const std::string &id, const std::string &name, bool responding, bool selected, bool active) noexcept
    {
        if (m_id != id)
        {
            m_id = id;
            m_icon.setImageProvider(ABCore::AppIconProvider(id));
        }

        const CZAdaptiveColor color { selected && active ? AKTheme::White : responding ? AKTheme::Label : AKTheme::SystemRed };
        m_name.setText(name);
        m_name.setTextColor(color);
        m_state.setTextColor(color);
        m_state.setVisible(!responding);
        m_fill.setBackgroundColor(!selected ? CZAdaptiveColor(SK_ColorTRANSPARENT) :
            active ? AKTheme::ControlAccent : AKTheme::UnemphasizedSelectedContentBackground);
    }

private:
    std::string m_id;
    AKRoundSolidColor m_fill { 0, CZBorderRadius::Make(5), this };
    AKImageFrame m_icon { &m_fill };
    AKText m_name { "", &m_fill }, m_state { "", &m_fill };
};
}

ForceQuitWindow::ForceQuitWindow() noexcept : MPanelWindow("Force Quit Applications")
{
    setAppId(AppId);
    setClosesOnEscape(true);
    layout().setWidth(Width);
    layout().setHeight(Height);
    setMinSize(SkISize::Make(Width, Height));
    setMaxSize(SkISize::Make(Width, Height));

    m_body.layout().setFlex(1.f);
    m_body.layout().setMinHeight(0.f);
    m_body.layout().setPadding(YGEdgeHorizontal, Padding);
    m_body.layout().setPadding(YGEdgeTop, 8.f);
    m_body.layout().setPadding(YGEdgeBottom, Padding);
    m_body.layout().setGap(YGGutterRow, 12.f);

    m_message.setPassive();
    m_message.setFontSize(13.f);
    m_message.setTextColor(AKTheme::Label);
    m_message.setWraps(true);
    m_message.layout().setFlexShrink(0.f);
    m_message.setText("If an app doesn’t respond for a while, select its name and click Force Quit.");

    m_card.setBackgroundColor(CardColor);
    m_card.setStrokeColor(AKTheme::Separator);
    m_card.setStrokeWidth(1);
    m_card.enableChildrenClipping(true);
    m_card.layout().setFlex(1.f);
    m_card.layout().setMinHeight(0.f);

    m_list.layout().setFlex(1.f);
    m_list.layout().setMinHeight(0.f);
    m_list.layout().setMargin(YGEdgeAll, 1.f); // The card's border
    m_list.setRowHeight(AppRow::Height);
    m_list.setContentPadding(5.f);
    m_list.makeCell = []{ return std::make_unique<AppRow>(); };
    m_list.bindCell = [this](AKNode &cell, size_t index){
        if (index >= m_apps.size())
            return;

        const App &app { m_apps[index] };
        static_cast<AppRow&>(cell).show(app.id, app.name, app.responding, m_list.selected(app.id), m_list.activated());
    };
    m_list.onSelectionChanged.subscribe(this, [this]{ updateButton(); });
    m_list.onOpen = [this](const std::string &){ confirm(); };

    m_status.setPassive();
    m_status.setFontSize(13.f);
    m_status.setTextColor(AKTheme::SecondaryLabel);
    m_status.setVisible(false);
    m_status.layout().setPositionType(YGPositionTypeAbsolute);
    m_status.layout().setPosition(YGEdgeLeft, 12.f);
    m_status.layout().setPosition(YGEdgeTop, 10.f);

    m_footer.layout().setFlexShrink(0.f);
    m_footer.layout().setAlignItems(YGAlignCenter);
    m_footer.layout().setGap(YGGutterColumn, 12.f);
    m_hint.setPassive();
    m_hint.setFontSize(11.f);
    m_hint.setTextColor(AKTheme::SecondaryLabel);
    m_hint.setWraps(true);
    m_hint.layout().setFlex(1.f);
    m_hint.layout().setMinWidth(0.f);
    m_hint.setText("You can open this window by pressing Super+Alt+Escape.");
    m_quit.setStyle(AKButton::Style::Accent);
    m_quit.layout().setMinWidth(90.f);
    m_quit.layout().setFlexShrink(0.f);
    m_quit.onClick.subscribe(this, [this](const auto &){ confirm(); });
    updateButton();

    m_timer.setCallback([this](CZTimer*){ refresh(); });

    onMappedChanged.subscribe(this, [this]{
        // Told later: it may be about to be shown again (see show())
        if (mapped() || m_showing)
            return;

        m_timer.stop();
        m_call = sd_bus_slot_unref(m_call);
        m_dialog.reset();
    });

    m_bus = CZBus::GetOrMakeUser();
}

ForceQuitWindow::~ForceQuitWindow() noexcept
{
    sd_bus_slot_unref(m_call);
}

void ForceQuitWindow::show(UInt32 pid) noexcept
{
    if (mapped() && (activated() || (m_dialog && m_dialog->mapped() && m_dialog->activated())))
        return;

    // Behind other windows, minimized or in another workspace: as a new one, it comes forward here
    m_selectPid = pid;
    m_showing = true;
    m_dialog.reset();

    if (mapped())
        setMapped(false);

    refresh();
}

void ForceQuitWindow::present() noexcept
{
    m_showing = false;
    setKeyboardFocus(true);
    setMapped(true);
}

void ForceQuitWindow::refresh() noexcept
{
    m_call = sd_bus_slot_unref(m_call);

    const int r { !m_bus ? -ENOTCONN :
        sd_bus_call_method_async(m_bus->bus(), &m_call, "org.cuarzo.Crystals", "/org/cuarzo/Crystals", "org.cuarzo.Crystals", "Apps",
            [](sd_bus_message *reply, void *data, sd_bus_error *) -> int {
                static_cast<ForceQuitWindow*>(data)->refreshed(reply);
                return 0;
            }, this, "") };

    if (r < 0)
    {
        Log(CZWarning, CZLN, "Can't ask Crystals for the open apps: {}", strerror(-r));
        refreshed(nullptr);
    }
}

void ForceQuitWindow::refreshed(sd_bus_message *reply) noexcept
{
    m_timer.start(RefreshMs);

    if (!reply || sd_bus_message_is_method_error(reply, nullptr) || sd_bus_message_enter_container(reply, 'a', "(sub)") < 0)
    {
        if (reply && sd_bus_message_is_method_error(reply, nullptr))
            Log(CZWarning, CZLN, "Can't ask Crystals for the open apps: {}", sd_bus_message_get_error(reply)->message);

        setApps({});
        m_status.setText("The open apps can’t be listed.");
        m_status.setVisible(true);

        if (m_showing)
            present();

        return;
    }

    std::vector<App> apps;
    const char *windowId;
    UInt32 pid;
    int responding;

    while (sd_bus_message_read(reply, "(sub)", &windowId, &pid, &responding) > 0)
    {
        if (pid == 0 || pid == UInt32(getpid()))
            continue;

        // As named by the dock
        const auto entry { *windowId ? GetFirm()->xdgkit->desktopEntryForWindow(windowId) : nullptr };
        const std::string id { entry ? entry->id : *windowId ? std::string(windowId) : std::format("pid {}", pid) };
        auto app { std::find_if(apps.begin(), apps.end(), [&id](const App &a){ return a.id == id; }) };

        if (app == apps.end())
            app = apps.insert(apps.end(), { id, entry && !entry->name.empty() ? entry->name : id, {}, true });

        if (std::find(app->pids.begin(), app->pids.end(), pid) == app->pids.end())
            app->pids.push_back(pid);

        app->responding &= responding != 0;
    }

    std::sort(apps.begin(), apps.end(), [](const App &a, const App &b){
        if ((a.id == DeskAppId) != (b.id == DeskAppId))
            return b.id == DeskAppId;

        const int order { strcasecmp(a.name.c_str(), b.name.c_str()) };
        return order != 0 ? order < 0 : a.id < b.id;
    });

    m_status.setVisible(false);
    setApps(std::move(apps));

    if (!m_showing)
        return;

    std::vector<std::string> selected;

    for (const App &app : m_apps)
        if (m_selectPid != 0 && std::find(app.pids.begin(), app.pids.end(), m_selectPid) != app.pids.end())
        {
            selected.push_back(app.id);
            break;
        }

    m_list.select(selected);
    present();
}

void ForceQuitWindow::setApps(std::vector<App> apps) noexcept
{
    if (apps == m_apps)
        return;

    m_apps = std::move(apps);
    std::vector<std::string> ids;

    for (const App &app : m_apps)
        ids.push_back(app.id);

    m_list.setRows(std::move(ids));
    updateButton();
}

void ForceQuitWindow::updateButton() noexcept
{
    const auto selected { m_list.selection() };
    m_quit.setEnabled(!selected.empty());
    m_quit.textNode().setText(selected.size() == 1 && selected.front() == DeskAppId ? "Relaunch" : "Force Quit");
}

void ForceQuitWindow::confirm() noexcept
{
    const auto selected { m_list.selection() };

    if (selected.empty() || (m_dialog && m_dialog->mapped()))
        return;

    const bool relaunch { selected.size() == 1 && selected.front() == DeskAppId };
    std::string title { "Do you want to force the selected apps to quit?" };

    if (selected.size() == 1)
        for (const App &app : m_apps)
            if (app.id == selected.front())
                title = relaunch ? std::format("Do you want to relaunch “{}”?", app.name) :
                                   std::format("Do you want to force “{}” to quit?", app.name);

    m_dialog = std::make_unique<MDialog>(title, relaunch ? "Its windows will close." : "You will lose any unsaved changes.");
    m_dialog->setAppId(AppId);
    m_dialog->setIcon("warning", AKTheme::SystemOrange);
    m_dialog->addButton("Cancel", MDialog::Role::Cancel);
    m_dialog->addButton(relaunch ? "Relaunch" : "Force Quit", MDialog::Role::Default, [this, selected]{ quit(selected); return true; });
    m_dialog->open(*this);
}

void ForceQuitWindow::quit(const std::vector<std::string> &ids) noexcept
{
    // Their processes now, not when it was asked: they may have quit meanwhile
    for (const App &app : m_apps)
        if (std::find(ids.begin(), ids.end(), app.id) != ids.end())
            for (const UInt32 pid : app.pids)
            {
                Log(CZInfo, CZLN, "Force quitting {} (pid {})", app.name, pid);

                if (::kill(pid_t(pid), SIGKILL) != 0)
                    Log(CZWarning, CZLN, "Can't force quit {} (pid {}): {}", app.name, pid, strerror(errno));
            }

    m_timer.start(200); // They go from the list
}

void ForceQuitWindow::keyboardKeyEvent(const CZKeyboardKeyEvent &e)
{
    if (e.isPressed)
        switch (e.code)
        {
        case KEY_UP:
        case KEY_DOWN:
            m_list.move(e.code == KEY_UP ? -1 : 1, CZKeymap::ShiftHeld());
            break;
        case KEY_ENTER:
        case KEY_KPENTER:
            if (!e.isRepeat)
                confirm();
            break;
        case KEY_W:
            if (CZKeymap::CtrlHeld())
            {
                setMapped(false);
                return;
            }
            break;
        }

    MPanelWindow::keyboardKeyEvent(e);
}
