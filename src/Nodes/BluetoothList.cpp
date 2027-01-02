#include <Nodes/BluetoothList.h>
#include <Core/Types.h>
#include <CZ/AK/AKTheme.h>
#include <algorithm>

using Link = SVBluetoothDevice::Link;

static constexpr SkScalar RowHeight { 34.f };
static constexpr SkScalar BadgeSize { 26.f };
static constexpr SkScalar MaxHeight { RowHeight * 5.5f }; // A row cut in half: it scrolls
static constexpr size_t MaxNameChars { 24 };
static constexpr UInt32 FailureMs { 5000 };
static constexpr int LowBattery { 20 };

static void SetupText(AKText &text, SkScalar size, SkFontStyle::Weight weight, CZAdaptiveColor color) noexcept
{
    text.setPassive();
    text.setFontSize(size);
    text.setFontStyle(SkFontStyle(weight, SkFontStyle::kNormal_Width, SkFontStyle::kUpright_Slant));
    text.setTextColor(color);
}

/* -------------------------------------------- Row -------------------------------------------- */

BluetoothList::Row::Row(AKNode *parent) noexcept :
    AKPressable(CZBorderRadius::Make(7), parent),
    m_badge(0, CZBorderRadius::Make(Int32(BadgeSize / 2)), this)
{
    layout().setFlexDirection(YGFlexDirectionRow);
    layout().setAlignItems(YGAlignCenter);
    layout().setHeight(RowHeight);
    layout().setFlexShrink(0.f);
    layout().setPadding(YGEdgeHorizontal, 6.f);
    layout().setGap(YGGutterColumn, 8.f);

    for (AKNode *n : std::initializer_list<AKNode*>{ &m_badge, &m_icon, &m_spinner, &m_battery })
        n->setPassive();

    m_badge.layout().setWidth(BadgeSize);
    m_badge.layout().setHeight(BadgeSize);
    m_badge.layout().setJustifyContent(YGJustifyCenter);
    m_badge.layout().setAlignItems(YGAlignCenter);
    SetupText(m_name, 13.f, SkFontStyle::kNormal_Weight, AKTheme::Label);
    SetupText(m_level, 11.f, SkFontStyle::kNormal_Weight, AKTheme::SecondaryLabel);
    m_name.layout().setFlex(1.f);
    m_level.layout().setMargin(YGEdgeRight, -5.f); // Closer to its icon
    m_spinner.setVisible(false);
}

void BluetoothList::Row::set(const SVBluetoothDevice &d) noexcept
{
    device = d;
    m_name.setText(ShortText(d.name, MaxNameChars));
    m_icon.setIconFromName(d.iconName());
    m_icon.setColor(d.connected() ? AKTheme::White : AKTheme::Label);
    m_badge.setBackgroundColor(d.connected() ? AKTheme::SystemBlue : AKTheme::QuaternarySystemFill);

    const bool busy { d.link == Link::Connecting || d.link == Link::Disconnecting };
    m_spinner.setVisible(busy);

    if (busy) m_spinner.start();
    else      m_spinner.stop();

    const bool battery { d.battery >= 0 && !busy };
    m_level.setVisible(battery);
    m_battery.setVisible(battery);

    if (battery)
    {
        m_level.setText(std::to_string(d.battery) + "%");
        m_battery.setIconFromName(d.battery <= LowBattery ? "battery_alert" : d.battery < 50 ? "battery_3_bar" : d.battery < 85 ? "battery_5_bar" : "battery_full");
        m_battery.setColor(d.battery <= LowBattery ? AKTheme::SystemRed : AKTheme::SecondaryLabel);
    }
}

void BluetoothList::Row::setAction(const std::string &text) noexcept
{
    for (AKNode *n : std::initializer_list<AKNode*>{ &m_badge, &m_spinner, &m_level, &m_battery })
        n->setVisible(false);

    layout().setHeight(30.f);
    m_name.setText(text);
}

/* --------------------------------------- BluetoothList --------------------------------------- */

BluetoothList::BluetoothList(AKNode *parent) noexcept :
    AKContainer(YGFlexDirectionColumn, false, parent)
{
    layout().setPadding(YGEdgeHorizontal, 6.f);
    layout().setPadding(YGEdgeBottom, 6.f);
    layout().setGap(YGGutterRow, 2.f);

    SetupText(m_title, 12.f, SkFontStyle::kSemiBold_Weight, AKTheme::Label);
    m_title.layout().setMargin(YGEdgeHorizontal, 6.f);
    m_title.layout().setMargin(YGEdgeVertical, 4.f);
    SetupText(m_message, 11.f, SkFontStyle::kNormal_Weight, AKTheme::SecondaryLabel);
    m_message.layout().setMargin(YGEdgeHorizontal, 6.f);
    m_message.layout().setMargin(YGEdgeVertical, 4.f);

    m_scroll.layout().setWidthPercent(100.f);
    m_scroll.verticalBar().setRailVisible(false);
    m_scroll.horizontalBar().setRailVisible(false);
    m_list.layout().setWidthPercent(100.f);

    m_settings.setAction("Bluetooth Settings…");
    m_settings.onClick.subscribe(this, [this](const auto &){
        if (onSettings)
            onSettings();
    });

    m_failureTimer.setCallback([this](CZTimer*){
        m_failure.clear();
        update();
    });

    m_bluetooth->onChanged.subscribe(this, [this]{ update(); });
    m_bluetooth->onFailed.subscribe(this, [this](const SVBluetoothDevice &device, const std::string &){
        m_failure = "Couldn't connect to \"" + ShortText(device.name, MaxNameChars) + "\".";
        m_failureTimer.start(FailureMs);
        update();
    });

    update();
}

void BluetoothList::update() noexcept
{
    const SVBluetoothState &s { m_bluetooth->state() };
    std::vector<const SVBluetoothDevice*> devices;

    if (s.enabled)
        for (const auto &d : s.devices)
            if (d.known())
                devices.push_back(&d);

    while (m_rows.size() > devices.size())
        m_rows.pop_back();

    while (m_rows.size() < devices.size())
    {
        auto &row { m_rows.emplace_back(std::make_unique<Row>(&m_list)) };
        row->onClick.subscribe(this, [this, row = row.get()](const auto &){ press(row->device); });
    }

    for (size_t i = 0; i < devices.size(); i++)
        m_rows[i]->set(*devices[i]);

    const bool scrolls { RowHeight * SkScalar(devices.size()) > MaxHeight };
    m_scroll.setVisible(!devices.empty());
    m_scroll.layout().setHeight(std::min(MaxHeight, RowHeight * SkScalar(devices.size())));
    m_list.layout().setPadding(YGEdgeRight, scrolls ? 12.f : 0.f); // The scroll bar never over the rows

    const std::string message { s.loaded && !s.enabled ? "Bluetooth is off." : !m_failure.empty() ? m_failure : !s.loaded ? "" :
                                devices.empty() ? "No devices. Add one in Bluetooth Settings." : "" };
    m_message.setText(message);
    m_message.setVisible(!message.empty());

    if (onResized)
        onResized();
}

void BluetoothList::press(const SVBluetoothDevice &device) noexcept
{
    const SVBluetoothDevice d { device }; // Its row may change meanwhile

    if (d.connected() || d.link == Link::Connecting)
        m_bluetooth->disconnect(d.path);
    else
        m_bluetooth->connect(d.path);
}
