#include <Marco/MScreen.h>
#include <Core/CZDate.h>
#include <cmath>
#include <Surfaces/TopbarSurface.h>
#include <Nodes/TopbarItem.h>
#include <Core/Firmament.h>
#include <Core/Assets.h>
#include <CZ/Services/SVStatus.h>
#include <Menus/SystemMenu.h>
#include <Menus/AppMenu.h>
#include <CZ/Services/SVNotificationsClient.h>
#include <AK/AKTheme.h>
#include <AK/Nodes/AKImageFrame.h>

TopbarSurface::TopbarSurface(MScreen &screen) noexcept : m_screen(screen)
{
    setBlurMaterial(MBlurMaterial::MenuBar);
    screen.userData = this;
    setScreen(&screen);

    logo.setIcon(GetFirm()->assets.logo);
    logo.menu = GetFirm()->systemMenu->menu();

    // The logo keeps its own colors in light mode, white and upside down in dark mode.
    if (logo.icon)
    {
        const auto tintLogo = [this]{
            const bool dark { logo.icon->colorScheme() == CZColorScheme::Dark };
            logo.icon->enableReplaceImageColor(dark);
            logo.icon->setColor(SK_ColorWHITE);
            logo.icon->setTransform(dark ? CZTransform::Rotated180 : CZTransform::Normal);
        };
        tintLogo();
        logo.icon->onColorSchemeChanged.subscribe(this, [tintLogo](CZColorScheme){ tintLogo(); });
    }

    vibrancy.layout().setWidthPercent(100.f);
    vibrancy.layout().setHeightPercent(100.f);
    vibrancy.layout().setFlexDirection(YGFlexDirectionRow);
    vibrancy.layout().setAlignItems(YGAlignCenter);


    // Application title (bold), left. Opens the default application menu.
    appTitle.setText("Desk");
    appTitle.title->setFontStyle(SkFontStyle::Bold());
    appTitle.menu = GetFirm()->appMenu->menu();

    menusArea.layout().setFlexDirection(YGFlexDirectionRow);
    menusArea.layout().setAlignItems(YGAlignCenter);
    menusArea.layout().setHeightPercent(100.f);

    outline.layout().setPositionType(YGPositionTypeAbsolute);
    outline.layout().setPosition(YGEdgeTop, 0.f);
    outline.layout().setHeightPercent(100.f);
    outline.setVisible(false);
    const auto tintOutline = [this]{ outline.setBackgroundColor(AKTheme::ControlHoverFill.resolve(outline.colorScheme())); };
    tintOutline();
    outline.onColorSchemeChanged.subscribe(this, [tintOutline](CZColorScheme){ tintOutline(); });

    setColor(CZAdaptiveColor(0));
    setExclusiveEdge(CZEdgeTop);
    setScope("cz-firmament-topbar"); // Crystals puts it in its shell layer (above every other surface)
    setLayer(Layer::Overlay);
    setAnchor(CZEdgeLeft | CZEdgeTop | CZEdgeRight);
    requestAvailableWidth();
    setMapped(true);

    // Show the active menu bar (Desk by default) on this new screen.
    GetFirm()->renderTopbar(this);

    spacer.layout().setFlex(10.f);

    // Date and time in the right corner, styled like the menu titles.
    clock.setFontStyle(SkFontStyle(
        SkFontStyle::Weight::kMedium_Weight,
        SkFontStyle::Width::kNormal_Width,
        SkFontStyle::Slant::kUpright_Slant));
    clock.setText(CZDate::ClockText());

    // Status indicators (network, volume, battery), right before the clock. Pressing them opens the
    // control panel (the icons take no input: the whole group does).
    indicators.layout().setAlignItems(YGAlignCenter);
    updateStatus();

    // Notifications button (Gazette's notification center), tinted like the text
    updateNotifications();

    // The screen recording's stop button, before the indicators
    for (const char *name : { "media-playback-stop-symbolic", "media-record-symbolic" })
    {
        if (auto img { GetFirm()->assets.loadIcon(name, Int32(TOPBAR_ICON_SIZE * 2 * TOPBAR_MAX_SCALE)) })
        {
            recordingItem.setIcon(img);
            break;
        }
    }

    if (recordingItem.icon)
    {
        recordingItem.icon->enableReplaceImageColor(true);
        const auto tintStop = [this]{ recordingItem.icon->setColor(AKTheme::Text.resolve(recordingItem.icon->colorScheme())); };
        tintStop();
        recordingItem.icon->onColorSchemeChanged.subscribe(this, [tintStop](CZColorScheme){ tintStop(); });
    }
    else
        recordingItem.setText("Stop");

    updateRecording();
    updateUIScale();
}

void TopbarSurface::updateUIScale() noexcept
{
    const float s { GetFirm()->uiScale() };

    if (s == m_uiScale)
        return;

    m_uiScale = s;
    const float height { std::round(TOPBAR_HEIGHT * s) };
    layout().setHeight(height);
    layout().setMaxHeight(height);
    layout().setMinHeight(height);
    setExclusiveZone(Int32(height) + TOPBAR_WINDOW_GAP); // A small gap between the bar and maximized windows
    vibrancy.layout().setPadding(YGEdgeHorizontal, TOPBAR_SIDE_PADDING * s);
    clock.setFontSize(TOPBAR_FONT_SIZE * s);
    clock.layout().setMargin(YGEdgeHorizontal, TOPBAR_ITEM_PADDING * s);
    outline.setBorderRadius(CZBorderRadius::Make(Int32(std::round(4 * s))));
    logo.setUIScale(s);
    appTitle.setUIScale(s);
    notificationsItem.setUIScale(s);
    recordingItem.setUIScale(s);
    indicators.layout().setMargin(YGEdgeHorizontal, TOPBAR_ITEM_PADDING * 0.5f * s);

    for (StatusIcon *icon : { &network, &volume, &battery })
        icon->setUIScale(s);

    for (AKNode *child : menusArea.children())
        if (auto *item { dynamic_cast<TopbarItem*>(child) })
            item->setUIScale(s);

    setActiveItem(nullptr);
}

void TopbarSurface::updateStatus() noexcept
{
    const SVStatus &status { *GetFirm()->status };
    network.setIconName(status.networkIcon);
    volume.setIconName(status.volumeIcon);
    battery.setIconName(status.batteryIcon);
}

void TopbarSurface::updateNotifications() noexcept
{
    const SVNotificationsClient &n { *GetFirm()->notifications };
    notificationsItem.setVisible(n.available());

    const std::string icon { n.doNotDisturb() ? "notifications-disabled-symbolic" : "notifications-symbolic" };

    if (icon != m_notificationsIcon)
    {
        m_notificationsIcon = icon;

        for (const char *name : { icon.c_str(), n.doNotDisturb() ? "notification-disabled-symbolic" : "notification-symbolic" })
        {
            if (auto img { GetFirm()->assets.loadIcon(name, Int32(TOPBAR_ICON_SIZE * 2 * TOPBAR_MAX_SCALE)) })
            {
                notificationsItem.setIcon(img);
                break;
            }
        }

        if (notificationsItem.icon)
        {
            notificationsItem.icon->enableReplaceImageColor(true);
            const auto tint = [this]{ notificationsItem.icon->setColor(AKTheme::Text.resolve(notificationsItem.icon->colorScheme())); };
            tint();
            notificationsItem.icon->onColorSchemeChanged.subscribe(this, [tint](CZColorScheme){ tint(); });
        }

        notificationsItem.setUIScale(m_uiScale > 0.f ? m_uiScale : GetFirm()->uiScale());
    }

    // Some in the center never seen (until it's shown)
    notificationsItem.setBadge(n.unseenCount() > 0);

    // Outlined while its center is open on this screen
    if (n.centerShown() && n.centerScreen() == m_screen.props().name && notificationsItem.visible())
        setActiveItem(&notificationsItem); // Again: its icon may have changed
    else if (!GetFirm()->activeTopbarItem && outline.visible())
        setActiveItem(nullptr);
}

void TopbarSurface::updateRecording() noexcept
{
    recordingItem.setVisible(GetFirm()->recording);
}

void TopbarSurface::setActiveItem(AKNode *item) noexcept
{
    if (!item)
    {
        outline.setVisible(false);
        return;
    }

    outline.layout().setPosition(YGEdgeLeft, item->worldRect().x() - TOPBAR_OUTLINE_PADDING * m_uiScale);
    outline.layout().setWidth(item->worldRect().width() + 2 * TOPBAR_OUTLINE_PADDING * m_uiScale);
    outline.setVisible(true);
}

void TopbarSurface::pointerButtonEvent(const CZPointerButtonEvent &e)
{
    MLayerSurface::pointerButtonEvent(e);

    // The indicators: toggle the control panel on press (like macOS).
    if (e.button == BTN_LEFT && e.pressed)
    {
        for (AKNode *n { scene().nodeAt(AKApp::Get()->pointer().pos()) }; n; n = n->parent())
        {
            if (n == &indicators)
            {
                GetFirm()->toggleControlPanel(this, &e);
                return;
            }

            // The screen recording's stop button
            if (n == &recordingItem)
            {
                GetFirm()->setActiveTopbarItem(nullptr);
                GetFirm()->stopRecording();
                return;
            }

            // The notifications button: Gazette's center, on this screen
            if (n == &notificationsItem)
            {
                GetFirm()->setActiveTopbarItem(nullptr);
                GetFirm()->closeControlPanel();
                GetFirm()->notifications->toggleCenter(m_screen.props().name);
                return;
            }
        }
    }

    if (e.button == BTN_LEFT && scene().nodeAt(AKApp::Get()->pointer().pos()) == &vibrancy)
        GetFirm()->setActiveTopbarItem(nullptr);
}
