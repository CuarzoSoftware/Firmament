#ifndef BLUETOOTHLIST_H
#define BLUETOOTHLIST_H

#include <CZ/Services/SVBluetooth.h>
#include <CZ/AK/Nodes/AKContainer.h>
#include <CZ/AK/Nodes/AKPressable.h>
#include <CZ/AK/Nodes/AKRoundSolidColor.h>
#include <CZ/AK/Nodes/AKActivityIndicator.h>
#include <CZ/AK/Nodes/AKFontIcon.h>
#include <CZ/AK/Nodes/AKScroll.h>
#include <CZ/AK/Nodes/AKText.h>
#include <CZ/Core/CZTimer.h>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace CZ;

/**
 * @brief The user's Bluetooth devices in the control panel, like those of macOS's Control Center.
 *
 * Each with its icon (blue while connected) and battery level: pressing one connects or disconnects
 * it. New ones are paired in System Settings, which its last row opens.
 */
class BluetoothList final : public AKContainer
{
public:
    BluetoothList(AKNode *parent) noexcept;

    /// "Bluetooth Settings…" was pressed.
    std::function<void()> onSettings;

    /// Its height may have changed.
    std::function<void()> onResized;

private:
    // [round icon][name][battery level, icon / spinner], or only a text (setAction())
    class Row final : public AKPressable
    {
    public:
        Row(AKNode *parent) noexcept;
        void set(const SVBluetoothDevice &device) noexcept;
        void setAction(const std::string &text) noexcept;
        SVBluetoothDevice device;
    private:
        AKRoundSolidColor m_badge;
        AKFontIcon m_icon { "bluetooth", 15, &m_badge };
        AKText m_name { "", this };
        AKActivityIndicator m_spinner { 14, this };
        AKText m_level { "", this };
        AKFontIcon m_battery { "battery_full", 15, this };
    };

    void update() noexcept;
    void press(const SVBluetoothDevice &device) noexcept;

    std::shared_ptr<SVBluetooth> m_bluetooth { SVBluetooth::GetOrMake() };
    AKText m_title { "Devices", this };
    AKScroll m_scroll { this };         // Up to MaxHeight, then it scrolls
    AKContainer m_list { YGFlexDirectionColumn, false, &m_scroll };
    AKText m_message { "", this };      // Off, no devices, or why one couldn't connect: below, so the rows don't move
    Row m_settings { this };
    std::vector<std::unique_ptr<Row>> m_rows;
    std::string m_failure;              // For a few seconds
    CZTimer m_failureTimer;
};

#endif // BLUETOOTHLIST_H
