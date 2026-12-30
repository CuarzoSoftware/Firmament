#include <Core/Firmament.h>
#include <Core/Log.h>
#include <Marco/MScreen.h>
#include <fstream>
#include <cctype>
#include <unistd.h>
#include <chrono>
#include <ctime>

#include <Models/TopbarModel.h>
#include <Models/MenuModel.h>
#include <Surfaces/TopbarSurface.h>
#include <Surfaces/MenuSurface.h>
#include <Nodes/MenuRow.h>
#include <CZ/Marco/Nodes/MMenuView.h>
#include <CZ/Marco/Nodes/MMenuDivider.h>
#include <Nodes/TopbarItem.h>
#include <AK/AKApp.h>
#include <algorithm>
#include <Menus/SystemMenu.h>
#include <CZ/Services/SVNotificationsClient.h>
#include <CZ/Core/CZBus.h>
#include <systemd/sd-bus.h>
#include <CZ/Services/SVStatus.h>
#include <Core/BatteryAlerts.h>
#include <Surfaces/ControlPanel.h>
#include <Core/Controls.h>
#include <Core/CZTime.h>
#include <Core/CZDate.h>
#include <XDG/XDGINI.h>
#include <filesystem>
#include <cmath>
#include <cstring>
#include <Menus/DeskMenus.h>
#include <Menus/AppMenu.h>
#include <Menus/NativeMenus.h>
#include <Apps/AppActions.h>
#include <XDG/XDGDesktopEntry.h>

#include <Heaven/Bar/HNClient.h>
#include <Heaven/Bar/HNTopbar.h>
#include <Heaven/Bar/HNMenu.h>
#include <Heaven/Bar/HNToggle.h>
#include <Heaven/Bar/HNWithParent.h>
#include <Heaven/Bar/HNWithTitle.h>
#include <Heaven/Bar/HNWithIcon.h>
#include <Heaven/Bar/HNWithShortcut.h>
#include <Heaven/Bar/HNWithEnabled.h>
#include <Heaven/Bar/HNWithVisible.h>
#include <Core/Events/CZInputEvent.h>

static Firmament *_firm;

Firmament *GetFirm() noexcept { return _firm; }

// --- Heaven object helpers ------------------------------------------------

static HNObject *ParentOf(HNObject *o) noexcept
{
    auto *w { dynamic_cast<HNWithParent*>(o) };
    return w ? w->parent() : nullptr;
}

static std::string hnTitle(HNObject *o) noexcept
{
    auto *w { dynamic_cast<HNWithTitle*>(o) };
    return w ? w->title() : std::string {};
}

static std::string hnIcon(HNObject *o) noexcept
{
    auto *w { dynamic_cast<HNWithIcon*>(o) };
    return w ? w->icon() : std::string {};
}

static HNShortcut hnShortcut(HNObject *o) noexcept
{
    auto *w { dynamic_cast<HNWithShortcut*>(o) };
    return w ? w->shortcut() : HNShortcut {};
}

static bool hnVisible(HNObject *o) noexcept
{
    auto *w { dynamic_cast<HNWithVisible*>(o) };
    return w ? w->visible() : true;
}

// Node representing an action/toggle/divider (their node is stored directly in userData).
static MMenuItem *itemNode(HNObject *o) noexcept
{
    switch (o->type())
    {
    case HNObject::Action:
    case HNObject::Toggle:
    case HNObject::Divider:
        return static_cast<MMenuItem*>(o->userData);
    default:
        return nullptr;
    }
}

// The row of an action or toggle.
static MenuRow *rowOf(HNObject *o) noexcept
{
    return dynamic_cast<MenuRow*>(itemNode(o));
}

// Applies the object's icon pixels (if any) to its node or menu model.
static void applyIconPixels(HNObject *o) noexcept
{
    auto *w { dynamic_cast<HNWithIcon*>(o) };

    if (!w)
        return;

    if (o->type() == HNObject::Menu)
    {
        if (auto *m { MenuModel::From(o) })
            m->setIconPixels(w->iconPixels(), w->isFlat());
    }
    else if (auto *n { o->type() == HNObject::Action ? rowOf(o) : nullptr }) // Toggles have their mark
        n->setIconPixels(w->iconPixels(), w->isFlat());
}

// Forwards a click to the app, with an activation token so it can focus the window it opens.
static void ClickWithToken(HNObject *o) noexcept
{
    GetFirm()->requestActivationToken([object = CZWeak<HNObject>(o)](const std::string &token){
        if (object)
            object->click(token);
    });
}

static bool hnEnabled(HNObject *o) noexcept
{
    auto *w { dynamic_cast<HNWithEnabled*>(o) };
    return w ? w->enabled() : true;
}

// The AK node an object contributes to its parent MENU's popup content.
static AKNode *nodeFor(HNObject *o) noexcept
{
    if (o->type() == HNObject::Menu)
    {
        auto *m { MenuModel::From(o) };
        return m ? m->subMenuItem() : nullptr;
    }
    return itemNode(o);
}

// --------------------------------------------------------------------------

Firmament::Firmament() noexcept
{
    _firm = this;

    marco = MApp::Make();
    if (!marco)
        return;

    xdgkit = XDGKit::Make();
    if (!xdgkit)
        return;

    assets.init();

    loadSettings();
    systemMenu = std::make_unique<SystemMenu>();
    deskMenus = std::make_unique<DeskMenus>();
    appMenu = std::make_unique<AppMenu>();
    nativeMenus = std::make_unique<NativeMenus>();
    appActions = std::make_unique<AppActions>();
    m_activeSource = &deskMenus->topbar; // Desk by default

    // Before the bars (they show it).
    status = SVStatus::GetOrMake();
    status->onChanged.subscribe(this, [this]{
        Log(CZDebug, CZLN, "Status: {}, {}, {}", status->networkInfo, status->volumeInfo, status->batteryInfo);

        for (MScreen *s : marco->screens())
            if (auto *tb { static_cast<TopbarSurface*>(s->userData) })
                tb->updateStatus();

        if (controlPanel && controlPanel->mapped())
            controlPanel->updateStatus();
    });

    controls = std::make_unique<Controls>();
    controls->onChanged.subscribe(this, [this]{
        if (controlPanel && controlPanel->mapped())
            controlPanel->updateStatus();
    });

    // Dark mode changed elsewhere (e.g. GNOME's settings): the tile follows.
    marco->onColorSchemeChanged.subscribe(this, [this](CZColorScheme){
        if (controlPanel && controlPanel->mapped())
            controlPanel->updateStatus();
    });

    // Before the bars (they show its button)
    notifications = SVNotificationsClient::GetOrMake();
    notifications->onChanged.subscribe(this, [this]{
        for (MScreen *s : marco->screens())
            if (auto *tb { static_cast<TopbarSurface*>(s->userData) })
                tb->updateNotifications();
    });

    batteryAlerts = std::make_unique<BatteryAlerts>();

    initScreens();
    initHeaven();
    initBus();

    m_clockTimer = std::make_unique<CZTimer>([this](CZTimer *){ updateClock(); scheduleClock(); });
    scheduleClock();
}

Firmament::~Firmament() noexcept
{
    sd_bus_slot_unref(m_busSlot);
    sd_bus_slot_unref(m_recordingSlot);
}

// --------------------------------------------------------------------------
// Clock
// --------------------------------------------------------------------------

static std::filesystem::path SettingsPath() noexcept
{
    std::filesystem::path dir;

    if (const char *config { getenv("XDG_CONFIG_HOME") }; config && config[0] == '/')
        dir = config;
    else if (const char *home { getenv("HOME") }; home && home[0] == '/')
        dir = std::filesystem::path(home) / ".config";

    return dir / "cz-firmament" / "firmament.conf";
}

void Firmament::loadSettings() noexcept
{
    std::error_code ec;

    if (!std::filesystem::is_regular_file(SettingsPath(), ec))
        return;

    auto ini { XDGINI::LoadFile(SettingsPath()) };

    if (!ini)
        return;

    if (auto group { ini->find("Topbar") }; group != ini->end())
        if (auto it { group->second.find("Scale") }; it != group->second.end())
        {
            const float value { std::strtof(it->second.c_str(), nullptr) };

            for (const float scale : TOPBAR_SCALES)
                if (std::fabs(scale - value) < 0.01f)
                    m_uiScale = scale;
        }
}

void Firmament::saveSettings() noexcept
{
    const auto path { SettingsPath() };
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);

    const auto tmp { path.string() + ".tmp" };
    {
        std::ofstream out { tmp, std::ios::trunc };

        if (!out)
            return;

        out << "[Topbar]\nScale=" << m_uiScale << '\n';
    }

    std::filesystem::rename(tmp, path, ec);
}

void Firmament::setUIScale(float scale) noexcept
{
    // The closest supported one
    float closest { TOPBAR_SCALES[0] };

    for (const float s : TOPBAR_SCALES)
        if (std::fabs(s - scale) < std::fabs(closest - scale))
            closest = s;

    scale = closest;

    if (scale == m_uiScale)
        return;

    m_uiScale = scale;
    saveSettings();
    setActiveTopbarItem(nullptr);

    for (MScreen *s : marco->screens())
        if (auto *tb { static_cast<TopbarSurface*>(s->userData) })
            tb->updateUIScale();
}


// Crystals' screenshots and screen recordings (see its CaptureBus)
static constexpr const char *CrystalsName { "org.cuarzo.Crystals" };
static constexpr const char *CrystalsPath { "/org/cuarzo/Crystals" };
static constexpr const char *CrystalsScreenshot { "org.cuarzo.Crystals.Screenshot" };

static int SetBarScaleMethod(sd_bus_message *m, void *, sd_bus_error *)
{
    double scale { 0.0 };

    if (int r = sd_bus_message_read(m, "d", &scale); r < 0)
        return r;

    GetFirm()->setUIScale(float(scale));
    return sd_bus_reply_method_return(m, "");
}

static int GetBarScaleMethod(sd_bus_message *m, void *, sd_bus_error *)
{
    return sd_bus_reply_method_return(m, "d", double(GetFirm()->uiScale()));
}

static int ShowForceQuitMethod(sd_bus_message *m, void *, sd_bus_error *)
{
    GetFirm()->systemMenu->showForceQuit();
    return sd_bus_reply_method_return(m, "");
}

static const sd_bus_vtable FirmamentVTable[]
{
    SD_BUS_VTABLE_START(0),
    SD_BUS_METHOD("SetBarScale", "d", "", SetBarScaleMethod, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("ShowForceQuit", "", "", ShowForceQuitMethod, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("GetBarScale", "", "d", GetBarScaleMethod, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_VTABLE_END
};

void Firmament::initBus() noexcept
{
    m_bus = CZBus::GetOrMakeUser();

    if (!m_bus)
        return;

    sd_bus_add_object_vtable(m_bus->bus(), &m_busSlot, "/org/cuarzo/Firmament", "org.cuarzo.Firmament", FirmamentVTable, nullptr);

    if (int r = sd_bus_request_name(m_bus->bus(), "org.cuarzo.Firmament", 0); r < 0)
        Log(CZError, CZLN, "Couldn't own org.cuarzo.Firmament: {}", strerror(-r));

    // Crystals' screen recordings: the stop button. Its changes, and whether one is running already
    // (e.g. restarted while recording)
    const auto recordingChanged = [](sd_bus_message *m, void *data, sd_bus_error *) -> int {
        if (sd_bus_message_is_method_error(m, nullptr))
            return 0; // Not Crystals (or an older one)

        int recording { 0 };

        if (sd_bus_message_read(m, "b", &recording) >= 0)
            static_cast<Firmament*>(data)->setRecording(recording);

        return 0;
    };

    sd_bus_match_signal_async(m_bus->bus(), &m_recordingSlot, nullptr, CrystalsPath, CrystalsScreenshot,
        "RecordingChanged", recordingChanged, nullptr, this);
    sd_bus_call_method_async(m_bus->bus(), nullptr, CrystalsName, CrystalsPath, CrystalsScreenshot,
        "IsRecording", recordingChanged, this, "");
}

void Firmament::setRecording(bool rec) noexcept
{
    if (recording == rec)
        return;

    recording = rec;

    for (MScreen *s : marco->screens())
        if (auto *tb { static_cast<TopbarSurface*>(s->userData) })
            tb->updateRecording();
}

void Firmament::stopRecording() noexcept
{
    if (!m_bus)
        return;

    sd_bus_call_method_async(m_bus->bus(), nullptr, CrystalsName, CrystalsPath, CrystalsScreenshot, "StopRecording",
        [](sd_bus_message *m, void *, sd_bus_error *) -> int {
            if (sd_bus_message_is_method_error(m, nullptr))
                Log(CZWarning, CZLN, "Couldn't stop the screen recording: {}", sd_bus_message_get_error(m)->message);
            return 0;
        }, nullptr, "");
}

void Firmament::updateClock() noexcept
{
    const std::string text { CZDate::ClockText() };

    for (MScreen *s : marco->screens())
        if (auto *tb { static_cast<TopbarSurface*>(s->userData) })
            tb->clock.setText(text);
}

void Firmament::scheduleClock() noexcept
{
    // Right after the next minute starts.
    const auto now { std::chrono::system_clock::now().time_since_epoch() };
    const auto ms { std::chrono::duration_cast<std::chrono::milliseconds>(now).count() };
    m_clockTimer->start(UInt32(60000 - ms % 60000 + 50));
}

void Firmament::initScreens() noexcept
{
    marco->onScreenPlugged.subscribe(this, [this](MScreen &s){ onScreenPlugged(s); });
    marco->onScreenUnplugged.subscribe(this, [this](MScreen &s){ onScreenUnplugged(s); });

    for (MScreen *s : marco->screens())
        onScreenPlugged(*s);
}

void Firmament::onScreenPlugged(MScreen &screen) noexcept
{
    if (screen.userData)
        return; // Already has a topbar

    Log(CZInfo, CZLN, "Screen plugged: {} ({} screen(s))", screen.props().name, marco->screens().size());
    new TopbarSurface(screen); // Sets screen.userData and renders the active menu bar

    // Refresh the app title (and app menu) on the new bar.
    if (heaven)
        updateActiveClient();
}

void Firmament::onScreenUnplugged(MScreen &screen) noexcept
{
    auto *topbar { static_cast<TopbarSurface*>(screen.userData) };
    screen.userData = nullptr;

    // The screen is still listed while this signal is emitted.
    const size_t remaining { marco->screens().size() - 1 };
    Log(CZInfo, CZLN, "Screen unplugged: {} ({} screen(s) left{})", screen.props().name, remaining,
        remaining == 0 ? ", e.g. the compositor switched VT; waiting for screens to come back" : "");

    if (!topbar)
        return;

    // Close the open topbar menu if it hangs from this bar (its popups can't outlive their parent).
    // Done for every pooled menu, since the one being replaced may still be mapped.
    bool closeMenus { activeTopbarItem && activeTopbarItem->scene() && activeTopbarItem->scene()->window() == topbar };

    for (auto *menu : { m_menuA.get(), m_menuB.get() })
        if (menu && menu->parent() == topbar)
            closeMenus = true;

    if (closeMenus)
    {
        setActiveTopbarItem(nullptr);

        for (auto *menu : { m_menuA.get(), m_menuB.get() })
        {
            if (menu && menu->parent() == topbar)
            {
                menu->setMapped(false);
                menu->setParent(nullptr);
            }
        }
    }

    // Drop the per-screen topbar nodes every menu created for this bar.
    MenuModel::RemoveTopbarItems(topbar);
    m_ghostItems.erase(topbar);
    delete topbar;
}

// --- Topbar rendering -----------------------------------------------------

// The ordered top-level menus of a source: read live from the Heaven topbar's children when it is
// Heaven-backed, or the static list for the built-in "Desk" bar.
static std::vector<MenuModel*> effectiveMenus(TopbarModel *src) noexcept
{
    std::vector<MenuModel*> menus;

    if (!src)
        return menus;

    if (auto *hn { src->hnTopbar() })
    {
        for (HNObject *child : hn->children())
            if (auto *m { MenuModel::From(child) }; m && m->visible())
                menus.push_back(m);
    }
    else
    {
        const auto &v { src->menus() };
        menus.assign(v.begin(), v.end());
    }

    return menus;
}

void Firmament::renderTopbar(TopbarSurface *surface) noexcept
{
    auto &area { surface->menusArea };

    while (!area.children().empty())
        area.children().back()->setParent(nullptr);

    // A disconnected app's titles (see startGhost()): items that open nothing
    if (m_ghost)
    {
        auto &items { m_ghostItems[surface] };

        if (items.empty())
            for (const std::string &title : m_ghostTitles)
            {
                items.emplace_back(std::make_unique<TopbarItem>());
                items.back()->setText(title);
            }

        for (auto &item : items)
        {
            item->setParent(&area);
            item->setUIScale(surface->uiScale());
        }

        return;
    }

    for (MenuModel *m : effectiveMenus(m_activeSource))
    {
        TopbarItem *item { m->topbarItem(surface) };
        item->setParent(&area);
        item->setUIScale(surface->uiScale());
    }
}

// --- Hierarchy logging ----------------------------------------------------

static std::string indent(int depth) noexcept { return std::string(depth * 2, ' '); }

// Logs a single menu item node (and, for submenus, recurses into their content).
static void logItemNode(AKNode *n, int depth) noexcept
{
    if (auto *row = dynamic_cast<MenuRow*>(n))
    {
        Log(CZDebug, "{}{} '{}'   [{}]", indent(depth), row->model() ? "> Menu:" : "-", row->text.text(),
            row->shortcut ? row->shortcut->shortcut().toSymbols() : "");

        if (row->model())
            for (AKNode *child : row->model()->content()->children())
                logItemNode(child, depth + 1);
    }
    else if (auto *d = dynamic_cast<MMenuDivider*>(n))
        Log(CZDebug, "{}- Divider: '{}'", indent(depth), d->title ? d->title->text() : "");
}

static void logMenuModel(MenuModel *m, int depth) noexcept
{
    if (!m)
        return;

    Log(CZDebug, "{}> Menu: '{}'", indent(depth), m->title());

    for (AKNode *child : m->content()->children())
        logItemNode(child, depth + 1);
}

void Firmament::logMenuHierarchy() noexcept
{
    // Resolve the source currently shown by the topbars: the active client's menu bar, or Desk.
    std::string appName { "Desk (built-in)" };

    if (auto *client { heaven ? heaven->activeClient() : nullptr })
        appName = "'" + client->name() + "' (id " + client->id() + ")";

    std::vector<MenuModel*> menus { effectiveMenus(m_activeSource) };

    Log(CZDebug, "===== Menu hierarchy =====");
    Log(CZDebug, "Client / topbar: {}", appName);
    Log(CZDebug, "Top-level menus: {}", menus.size());

    for (MenuModel *m : menus)
        logMenuModel(m, 1);

    Log(CZDebug, "==========================");
}

void Firmament::renderAllTopbars() noexcept
{
    if (!marco)
        return;

    for (MScreen *s : marco->screens())
        if (auto *tb { static_cast<TopbarSurface*>(s->userData) })
            renderTopbar(tb);
}

void Firmament::setActiveSource(TopbarModel *source) noexcept
{
    m_activeSource = source;
    renderAllTopbars();
}

void Firmament::reRenderIfActive(HNObject *container) noexcept
{
    if (container && container->type() == HNObject::Topbar && TopbarModel::From(container) == m_activeSource)
        renderAllTopbars();
}

// --- Topbar menu opening --------------------------------------------------

void Firmament::setActiveTopbarItem(TopbarItem *item, const CZInputEvent *grab, bool selectFirst) noexcept
{
    if (item && !item->menu)
        return; // non-opening item (e.g. the app title)

    // The app menu of an app that just disconnected (see startGhost())
    if (item && m_ghost && item->scene() && item->scene()->window() &&
        item == &static_cast<TopbarSurface*>(item->scene()->window())->appTitle)
        return;

    if (item && item->scene() && item->scene()->window())
    {
        if (activeTopbarItem.get() == item && m_activeMenu)
            return; // already open

        if (m_pendingTopbarItem.get() == item)
            return; // already waiting for its app

        auto *tb { static_cast<TopbarSurface*>(item->scene()->window()) };
        closeControlPanel(); // A menu replaces it
        activeTopbarItem.reset(item);
        tb->setActiveItem(item);

        // Its menu is still the one shown (back from an item whose app didn't answer yet): keep it
        if (m_activeMenu && m_activeMenu->mapped() && &m_activeMenu->content() == item->menu->content())
        {
            m_topbarMenuRequest++;
            m_pendingTopbarItem.reset();
            return;
        }

        const UInt64 request { ++m_topbarMenuRequest };
        m_pendingTopbarItem.reset();

        if (!grab)
            grab = &AKApp::Get()->latestInput();

        // An app's menu: let the app update it first (e.g. a "recent files" submenu), then open it.
        // The previous menu (if any) stays open meanwhile, so switching menus doesn't flicker.
        if (auto *hn { item->menu->hnMenu() })
        {
            m_pendingTopbarItem.reset(item);
            auto grabCopy { std::static_pointer_cast<CZInputEvent>(std::shared_ptr<CZEvent>(grab->copy())) };

            hn->aboutToShow([this, request, grabCopy, selectFirst, weakItem = CZWeak<TopbarItem>(item), weakMenu = CZWeak<HNMenu>(hn)]{
                if (request != m_topbarMenuRequest || !weakItem || activeTopbarItem.get() != weakItem.get())
                {
                    // Superseded (another menu, or closed): balance the aboutToShow()
                    if (weakMenu)
                        weakMenu->closed();
                    return;
                }

                m_pendingTopbarItem.reset();
                openTopbarMenu(weakItem.get(), grabCopy.get(), selectFirst);
            });
            return;
        }

        openTopbarMenu(item, grab, selectFirst);
        return;
    }

    // Close (also drops a menu waiting for its app).
    m_topbarMenuRequest++;
    m_pendingTopbarItem.reset();

    if (m_activeMenu)
        m_activeMenu->setMapped(false);

    hideTopbarOutline();
}

void Firmament::openTopbarMenu(TopbarItem *item, const CZInputEvent *grab, bool selectFirst) noexcept
{
    if (!item || !item->menu || !item->scene() || !item->scene()->window())
        return;

    auto *tb { static_cast<TopbarSurface*>(item->scene()->window()) };

    // Firmament owns two topbar-menu surfaces and alternates between them, reparenting the
    // activated menu's content into the free one for a smooth swap.
    if (!m_menuA) m_menuA = std::make_unique<MenuSurface>();
    if (!m_menuB) m_menuB = std::make_unique<MenuSurface>();

    MenuSurface *next { m_activeMenu.get() == m_menuA.get() ? m_menuB.get() : m_menuA.get() };

    m_prevMenu = m_activeMenu;
    m_activeMenu.reset(next);

    next->host(item->menu);
    next->beforeMap = [this]{
        if (m_prevMenu)
            m_prevMenu->setMapped(false);
    };

    // The keyboard is grabbed (see MMenu)
    next->openUnder(tb, item, grab, selectFirst);
}

void Firmament::afterActivationTokens(std::function<void()> fn) noexcept
{
    if (!fn)
        return;

    if (m_activationTokenRequests == 0)
        fn();
    else
        m_afterActivationTokens.push_back(std::move(fn));
}

void Firmament::requestActivationToken(std::function<void(const std::string &)> callback) noexcept
{
    m_activationTokenRequests++;

    auto done = [this, callback = std::move(callback)](const std::string &token){
        if (callback)
            callback(token);

        if (--m_activationTokenRequests == 0)
        {
            auto queued { std::move(m_afterActivationTokens) };
            m_afterActivationTokens.clear();

            for (auto &fn : queued)
                fn();
        }
    };

    // For the app the click is for
    marco->requestActivationToken(std::move(done), heaven ? heaven->activeClientAppId() : std::string {});
}

void Firmament::toggleControlPanel(TopbarSurface *topbar, const CZInputEvent *grab) noexcept
{
    if (controlPanel && controlPanel->mapped() && controlPanel->parent() == topbar)
    {
        closeControlPanel();
        return;
    }

    // Pressing the indicators while it's open: the compositor dismisses it (a press outside a popup)
    // before this press is handled here. That press closes it, it doesn't reopen it.
    if (controlPanel && controlPanel->parent() == topbar && CZTime::Ms() - m_controlPanelClosedMs < 250)
        return;

    // Replaces any open menu.
    setActiveTopbarItem(nullptr);

    if (!controlPanel)
    {
        controlPanel = std::make_unique<ControlPanel>();

        // Dismissed (clicking away, Escape...): drop the outline under the indicators, unless a
        // menu took its place.
        controlPanel->onMappedChanged.subscribe(this, [this]{
            if (!controlPanel->mapped())
                m_controlPanelClosedMs = CZTime::Ms();

            if (controlPanel->mapped() || m_activeMenu)
                return;

            for (MScreen *s : marco->screens())
                if (auto *tb { static_cast<TopbarSurface*>(s->userData) })
                    tb->setActiveItem(nullptr);
        });
    }

    if (controlPanel->mapped())
        controlPanel->setMapped(false);

    topbar->setActiveItem(&topbar->indicators);
    controlPanel->openUnder(topbar, &topbar->indicators, grab);
}

void Firmament::closeControlPanel() noexcept
{
    if (controlPanel && controlPanel->mapped())
        controlPanel->setMapped(false);
}

void Firmament::moveActiveTopbarItem(int direction, const CZInputEvent *grab) noexcept
{
    if (!activeTopbarItem || !activeTopbarItem->scene())
        return;

    auto *tb { static_cast<TopbarSurface*>(activeTopbarItem->scene()->window()) };

    if (!tb)
        return;

    // The bar's menus, left to right
    std::vector<TopbarItem*> items;

    const auto add = [&items](TopbarItem *item){
        if (item && item->menu && item->visible())
            items.push_back(item);
    };

    add(&tb->logo);
    add(&tb->appTitle);

    for (AKNode *child : tb->menusArea.children())
        add(dynamic_cast<TopbarItem*>(child));

    const auto it { std::find(items.begin(), items.end(), activeTopbarItem.get()) };

    if (it == items.end() || items.size() < 2)
        return;

    const size_t i { (size_t(it - items.begin()) + (direction > 0 ? 1 : items.size() - 1)) % items.size() };
    setActiveTopbarItem(items[i], grab, true);
}

void Firmament::onMenuUnmapped(MenuSurface *menu) noexcept
{
    // A topbar menu was dismissed (e.g. clicking away or pressing Escape) without another one
    // taking its place: drop the selection so the outline no longer sticks under its item.
    if (m_activeMenu.get() == menu)
    {
        m_closedTopbarItem = activeTopbarItem;
        m_closedTopbarTime = std::chrono::steady_clock::now();
        hideTopbarOutline();
    }
}

bool Firmament::topbarMenuOpenOrJustClosed(const TopbarItem *item) const noexcept
{
    if (!item)
        return false;

    if (activeTopbarItem.get() == item || m_pendingTopbarItem.get() == item)
        return true;

    using namespace std::chrono;
    return m_closedTopbarItem.get() == item && steady_clock::now() - m_closedTopbarTime < milliseconds(400);
}

void Firmament::hideTopbarOutline() noexcept
{
    activeTopbarItem.reset();
    m_activeMenu.reset();

    for (MScreen *s : marco->screens())
        if (auto *tb { static_cast<TopbarSurface*>(s->userData) })
            tb->setActiveItem(nullptr);
}

// --- Heaven wiring --------------------------------------------------------

void Firmament::initHeaven() noexcept
{
    // Besides Heaven clients, apps with DBusMenu menus (e.g. GTK ones with appmenu-gtk-module)
    HNBar::Options options;
    options.protocols = HNMenuProtocol::Native | HNMenuProtocol::DBusMenu;
    heaven = HNBar::GetOrMake(options);
    if (!heaven)
        return;

    heaven->onObjectCreated.subscribe(this, [this](HNObject *o){ onObjectCreated(o); });
    heaven->onObjectDestroyed.subscribe(this, [this](HNObject *o){ onObjectDestroyed(o); });

    heaven->onActiveClientChanged.subscribe(this, [this](HNBar*){ updateActiveClient(); });

    // The unregistered app's actions arrived/changed. If its menu bar is being replaced while one
    // of its menus is open, close it first (the old bar is destroyed right after this).
    appActions->onChanged.subscribe(this, [this]{
        if (m_activeSource && m_activeSource != appActions->topbar() && m_activeSource != &nativeMenus->topbar
            && m_activeSource != &deskMenus->topbar && !m_activeSource->hnTopbar())
            setActiveTopbarItem(nullptr);
        updateActiveClient();
    });
    heaven->onClientTopbarChanged.subscribe(this, [this](HNClient *c){ if (c == heaven->activeClient()) updateActiveClient(); });
    heaven->onClientNameChanged.subscribe(this, [this](HNClient *c){ if (c == heaven->activeClient()) updateActiveClient(); });
    heaven->onClientDestroyed.subscribe(this, [this](HNClient*){ updateActiveClient(); });

    heaven->onObjectTitleChanged.subscribe(this, [](HNObject *o){
        if (o->type() == HNObject::Menu) { if (auto *m { MenuModel::From(o) }) m->setTitle(hnTitle(o)); }
        else if (auto *row { rowOf(o) }) row->setText(hnTitle(o));
        else if (auto *divider { dynamic_cast<MMenuDivider*>(itemNode(o)) }) divider->setTitle(hnTitle(o));
    });
    heaven->onObjectIconChanged.subscribe(this, [](HNObject *o){
        if (o->type() == HNObject::Menu) { if (auto *m { MenuModel::From(o) }) m->setIconName(hnIcon(o)); }
        else if (o->type() == HNObject::Action && rowOf(o)) rowOf(o)->setIconName(hnIcon(o));
    });
    heaven->onObjectIconPixelsChanged.subscribe(this, [](HNObject *o){ applyIconPixels(o); });
    heaven->onObjectIconFlatChanged.subscribe(this, [](HNObject *o){
        if (auto *w { dynamic_cast<HNWithIcon*>(o) }; w && !w->iconPixels().empty())
            applyIconPixels(o);
    });
    heaven->onObjectShortcutChanged.subscribe(this, [](HNObject *o){
        if (auto *n { rowOf(o) }) n->setShortcut(hnShortcut(o));
    });
    heaven->onObjectVisibleChanged.subscribe(this, [this](HNObject *o){
        if (o->type() == HNObject::Menu)
        {
            if (auto *m { MenuModel::From(o) })
                m->setVisible(hnVisible(o));

            // A top-level menu of the bar shown now
            reRenderIfActive(ParentOf(o));
        }
        else if (auto *n { itemNode(o) })
            n->setHidden(!hnVisible(o));
    });
    heaven->onToggleStyleChanged.subscribe(this, [](HNToggle *t){
        if (auto *n { rowOf(t) }) n->setToggle(t->style(), t->state());
    });
    heaven->onObjectEnabledChanged.subscribe(this, [](HNObject *o){
        if (o->type() == HNObject::Menu) { if (auto *m { MenuModel::From(o) }) m->setEnabled(hnEnabled(o)); }
        else if (auto *n { rowOf(o) }) n->setEnabled(hnEnabled(o));
    });
    heaven->onToggleCheckedChanged.subscribe(this, [](HNToggle *t){
        if (auto *n { rowOf(t) }) n->setToggle(t->style(), t->state());
    });

    heaven->onObjectParentChanged.subscribe(this, [this](HNObject *o){
        HNObject *parent { ParentOf(o) };
        if (!parent)
            detachObject(o);
        else
            insertChild(parent, o, nullptr); // appended
    });

    heaven->onObjectInsertedBefore.subscribe(this, [this](HNObject *o, HNObject *sibling){
        if (HNObject *parent { ParentOf(o) })
            insertChild(parent, o, sibling);
    });

    updateActiveClient();
}

void Firmament::onObjectCreated(HNObject *o) noexcept
{
    switch (o->type())
    {
    case HNObject::Topbar:
        new TopbarModel(static_cast<HNTopbar*>(o));
        break;
    case HNObject::Menu:
        new MenuModel(static_cast<HNMenu*>(o));
        break;
    case HNObject::Action:
    {
        auto *n { new MenuRow(hnTitle(o)) };
        n->setIconName(hnIcon(o));
        n->setShortcut(hnShortcut(o));
        n->setEnabled(hnEnabled(o));
        n->setHidden(!hnVisible(o));
        n->onClicked = [o]{ ClickWithToken(o); };
        o->userData = static_cast<MMenuItem*>(n);
        applyIconPixels(o);
        break;
    }
    case HNObject::Toggle:
    {
        auto *t { static_cast<HNToggle*>(o) };
        auto *n { new MenuRow(hnTitle(o)) };
        n->setShortcut(hnShortcut(o));
        n->setToggle(t->style(), t->state());
        n->setEnabled(hnEnabled(o));
        n->setHidden(!hnVisible(o));
        n->onClicked = [o]{ ClickWithToken(o); };
        o->userData = static_cast<MMenuItem*>(n);
        break;
    }
    case HNObject::Divider:
    {
        auto *n { new MMenuDivider() };
        n->setTitle(hnTitle(o));
        n->setHidden(!hnVisible(o));
        o->userData = static_cast<MMenuItem*>(n);
        break;
    }
    }
}

void Firmament::onObjectDestroyed(HNObject *o) noexcept
{
    switch (o->type())
    {
    case HNObject::Topbar:
        delete TopbarModel::From(o);
        break;
    case HNObject::Menu:
        delete MenuModel::From(o);
        break;
    default:
        delete itemNode(o);
        o->userData = nullptr;
        break;
    }
}

void Firmament::insertChild(HNObject *parent, HNObject *child, HNObject *before) noexcept
{
    if (parent->type() == HNObject::Topbar)
    {
        // The topbar's per-screen items are laid out by renderTopbar(), which reads the topbar's
        // children directly, so we only need to refresh if this topbar is the active one.
        reRenderIfActive(parent);
        return;
    }

    if (parent->type() != HNObject::Menu)
        return;

    auto *pm { MenuModel::From(parent) };
    if (!pm)
        return;

    AKNode *childNode { nodeFor(child) };
    if (!childNode)
        return;

    if (AKNode *beforeNode { before ? nodeFor(before) : nullptr })
        childNode->insertBefore(beforeNode);
    else
        childNode->setParent(pm->content());
}

void Firmament::detachObject(HNObject *o) noexcept
{
    if (o->type() == HNObject::Menu)
    {
        if (auto *m { MenuModel::From(o) })
            m->detach();
        renderAllTopbars(); // it may have been a top-level menu of the active bar
    }
    else if (auto *n { itemNode(o) })
        n->setParent(nullptr);
}

// Reads the process name of @p pid from /proc/<pid>/comm (falls back to "pid <n>").
static std::string ProcessName(UInt32 pid) noexcept
{
    std::ifstream file { "/proc/" + std::to_string(pid) + "/comm" };
    std::string name;
    std::getline(file, name);

    if (name.empty())
        name = "pid " + std::to_string(pid);

    return name;
}

// Name for an app that isn't a registered Heaven client. In order of preference: the name the
// compositor reported, the app id's .desktop entry name, the app id itself and, only if the
// compositor sent nothing else, the process name of its pid.
static std::string UnregisteredAppName(const HNBar &heaven) noexcept
{
    if (!heaven.activeClientAppName().empty())
        return heaven.activeClientAppName();

    if (const auto &appId { heaven.activeClientAppId() }; !appId.empty())
    {
        if (auto entry { GetFirm()->xdgkit->desktopEntry(appId) }; entry && !entry->name.empty())
            return entry->name;

        return appId;
    }

    if (const UInt32 pid { heaven.activeClientPid() }; pid != 0)
        return ProcessName(pid);

    return {};
}

void Firmament::startGhost() noexcept
{
    m_ghostTitles.clear();

    for (MenuModel *m : effectiveMenus(m_activeSource))
        m_ghostTitles.push_back(m->title());

    Log(CZDebug, "The active app disconnected: its {} menu titles stay for now", m_ghostTitles.size());
    m_ghostItems.clear();
    m_ghost = true;
    m_shownClient.reset();
    setActiveTopbarItem(nullptr); // Its menus are going away
    setActiveSource(nullptr);     // Renders the titles

    if (!m_ghostTimer)
        m_ghostTimer = std::make_unique<CZTimer>([this](CZTimer*){ updateActiveClient(); });

    m_ghostTimer->start(GHOST_TOPBAR_MS);
}

void Firmament::endGhost() noexcept
{
    Log(CZDebug, "The disconnected app's menu titles go ({})", m_ghostTimer && m_ghostTimer->running() ? "next app" : "timeout");
    m_ghost = false;

    if (m_ghostTimer)
        m_ghostTimer->stop();

    // The next source replaces them (see updateActiveClient())
    for (auto &[surface, items] : m_ghostItems)
        for (auto &item : items)
            item->setParent(nullptr);

    m_ghostItems.clear();
    m_ghostTitles.clear();
}

HNClient *Firmament::activeHeavenClient() const noexcept
{
    auto *client { heaven ? heaven->activeClient() : nullptr };
    return client && !client->isSynthetic() ? client : nullptr;
}

void Firmament::updateActiveClient() noexcept
{
    std::string appName;
    TopbarModel *source { nullptr };
    bool nativeClient { false };
    std::string unregisteredAppId;

    auto *client { heaven->activeClient() };

    // Showing a disconnected app's titles: until the compositor names another app (or the timeout)
    if (m_ghost)
    {
        if (!client && heaven->activeClientPid() == m_shownPid && heaven->activeClientAppId() == m_shownAppId &&
            heaven->activeClientAppName() == m_shownAppName && m_ghostTimer->running())
            return;

        endGhost();
    }

    // The app shown went away (e.g. it quit with its last window), the compositor hasn't named the
    // next one yet: its titles stay meanwhile, instead of flashing the native or Desk menus
    else if (!client && m_shownClient && m_activeSource && m_activeSource->hnTopbar() &&
             heaven->activeClientPid() == m_shownPid && heaven->activeClientAppId() == m_shownAppId &&
             heaven->activeClientAppName() == m_shownAppName)
    {
        startGhost();
        return;
    }

    m_shownClient.reset(client);
    m_shownPid = heaven->activeClientPid();
    m_shownAppId = heaven->activeClientAppId();
    m_shownAppName = heaven->activeClientAppName();

    // Firmament's own windows (e.g. About This Computer, the Restart confirmation) belong to the
    // system, not to an app named after its process: Desk's menus stay meanwhile
    const bool own { !client && heaven->activeClientPid() == UInt32(getpid()) };

    // An app whose menus come from DBusMenu is like an unregistered one, except for its menu bar
    const bool unregistered { (!client || client->isSynthetic()) && !own && (heaven->activeClientPid() != 0 ||
                                                  !heaven->activeClientAppId().empty() ||
                                                  !heaven->activeClientAppName().empty()) };

    if (unregistered)
        unregisteredAppId = heaven->activeClientAppId();

    // Switching away from (or to another) unregistered app drops the current action menu bar:
    // stop showing it before AppActions destroys it.
    if (unregisteredAppId != appActions->appId())
    {
        if (appActions->topbar() && m_activeSource == appActions->topbar())
        {
            setActiveTopbarItem(nullptr);
            m_activeSource = &nativeMenus->topbar;
        }

        appActions->setAppId(unregisteredAppId); // async: onChanged re-runs this when actions arrive
    }

    if (client && !client->isSynthetic())
    {
        // A Heaven client: use its name and its published menu bar.
        appName = client->name();
        source = TopbarModel::From(client->activeTopbar());
        // Without menus: the window ones (it's still asked for About, Settings and Quit)
        if (!source)
            source = &nativeMenus->topbar;
    }
    else if (unregistered)
    {
        // An app that isn't a Heaven client (or hasn't registered yet), identified by the compositor.
        // Show the menus mapped from its D-Bus/.desktop actions, or the built-in "Window" menu. The
        // app menu switches to native mode.
        nativeClient = true;
        appName = UnregisteredAppName(*heaven);

        if (client)
            source = TopbarModel::From(client->activeTopbar()); // Its DBusMenu menus

        if (!source)
            source = appActions->topbar() ? appActions->topbar() : &nativeMenus->topbar;
    }
    else
    {
        // Nothing active (or Firmament's own window): show the built-in Desk defaults.
        appName = "Desk";
        source = &deskMenus->topbar;
    }

    setActiveSource(source);
    appMenu->setAppName(appName);
    appMenu->setNativeMode(nativeClient);
    systemMenu->setActiveApp(own ? 0 : heaven->activeClientPid());

    for (MScreen *s : marco->screens())
        if (auto *tb { static_cast<TopbarSurface*>(s->userData) })
            tb->appTitle.title->setText(appName);
}
