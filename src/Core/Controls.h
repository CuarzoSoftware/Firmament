#ifndef CONTROLS_H
#define CONTROLS_H

#include <Core/Types.h>
#include <Core/CZObject.h>
#include <Core/CZSignal.h>
#include <Core/CZTimer.h>
#include <Core/CZBus.h>
#include <Core/CZEventSource.h>
#include <CZ/Core/CZBusWorker.h>
#include <CZ/Core/CZFileMonitor.h>
#include <CZ/Services/SVBluetooth.h>
#include <map>
#include <sys/types.h>
#include <memory>
#include <string>
#include <vector>

struct sd_bus_slot;

using namespace CZ;

/**
 * @brief The system controls behind the control panel: radios, lights, appearance and session.
 *
 * - Wi-Fi: NetworkManager's WirelessEnabled.
 * - Bluetooth: see SVBluetooth.
 * - High performance: power-profiles-daemon's ActiveProfile, "performance" when on and
 *   "power-saver" when off (balanced if the daemon has no power saver).
 * - Display brightness and keyboard light: sysfs backlight/LEDs, set through logind
 *   (Session.SetBrightness, no root needed).
 * - Night Shift: warmer colors, by running gammastep (wlr gamma control, reset as soon as it
 *   exits). Its state is a file (`$XDG_CONFIG_HOME/cz-firmament/night-light`, "on" or "off"),
 *   remembered across sessions and also written by Settings' schedule task, so it's followed when
 *   it changes; the temperature is Settings' (`cz-settings/schedule.conf`, [NightShift] Temperature).
 * - Dark mode: the desktop's color-scheme preference (GNOME's setting, read by the XDG portal, so
 *   Marco, GTK, Qt and Chromium apps follow it).
 * - Session: lock (cz-doorman-lock, swaylock, or logind), suspend, restart, log out and power off (logind), and the
 *   system settings (GNOME Settings).
 *
 * States are kept in sync from D-Bus signals and rfkill events (sysfs values on refresh()), and
 * onChanged is emitted on changes. Nothing blocks the UI: D-Bus reads run on a CZBusWorker thread,
 * D-Bus writes and logind calls are async, and commands are spawned detached.
 */
class Controls final : public CZObject
{
public:
    Controls() noexcept;
    ~Controls() noexcept;

    bool wifiAvailable { false }, wifiEnabled { false };
    bool bluetoothAvailable { false }, bluetoothEnabled { false };
    bool performanceAvailable { false }, powerSaverAvailable { false };
    std::string powerProfile; ///< "performance", "balanced" or "power-saver", empty without power-profiles-daemon
    bool keyboardLightAvailable { false }, keyboardLightOn { false };
    bool nightLightAvailable { false }, nightLightOn { false };
    SkScalar brightness { -1.f }; ///< 0 to 1, -1 without a backlight

    void setWifi(bool enabled) noexcept;
    void setBluetooth(bool enabled) noexcept;
    void setPowerProfile(const std::string &profile) noexcept;
    void setPerformance(bool on) noexcept; ///< performance, or power-saver when off
    void setKeyboardLight(bool on) noexcept;
    void setBrightness(SkScalar value) noexcept; ///< Throttled: fine on every drag step
    void setDarkMode(bool dark) noexcept;
    void setNightLight(bool on) noexcept;
    bool darkMode() const noexcept;

    void lock() noexcept;
    void openSettings() noexcept;
    void openWiFiSettings() noexcept; ///< System Settings' Wi-Fi pane (or openSettings())
    void openBluetoothSettings() noexcept; ///< System Settings' Bluetooth pane (or openSettings())
    void openSoundSettings() noexcept; ///< System Settings' Sound pane (or openSettings())
    void suspend() noexcept;
    void restart() noexcept;
    void logOut() noexcept;
    void powerOff() noexcept;

    /// Re-reads the states not notified by events (brightness, keyboard light).
    void refresh() noexcept;

    CZSignal<> onChanged;

private:
    struct Radio { UInt8 type; bool soft, hard; };

    void initRfkill() noexcept;
    void readRfkill() noexcept;
    void rfkillBlock(UInt8 type, bool block) noexcept;
    void refreshWifi() noexcept;
    void refreshBluetooth() noexcept;
    void refreshPowerProfile() noexcept;
    void refreshLights() noexcept;
    void applyBrightness() noexcept;
    void setLogindBrightness(const char *subsystem, const std::string &name, UInt32 value) noexcept;
    void logindCall(const char *method, bool session) noexcept;
    void notify() noexcept;
    void applyNightLight(bool on) noexcept;
    void startNightLight() noexcept;
    void stopNightLight() noexcept;
    void nightLightExited() noexcept;
    void watchNightLightFiles() noexcept;
    void nightLightFilesChanged() noexcept;

    pid_t m_nightLightPid { -1 };
    std::shared_ptr<CZEventSource> m_nightLightWatch; // pidfd: gammastep exited
    std::vector<std::unique_ptr<CZFileMonitor>> m_nightLightFiles; // The state and the temperature
    int m_nightLightTemperature { 0 };                // Of the gammastep running

    std::shared_ptr<CZBus> m_system;
    sd_bus_slot *m_nmMatch {}, *m_ppdMatch {}, *m_ppdLegacyMatch {};
    std::shared_ptr<SVBluetooth> m_bluetooth { SVBluetooth::GetOrMake() };
    std::string m_ppdService; // The power-profiles-daemon name that answered

    std::shared_ptr<CZEventSource> m_rfkill;
    std::map<UInt32, Radio> m_radios;

    std::string m_backlight, m_keyboardLed; // sysfs names
    UInt32 m_backlightMax { 0 }, m_keyboardMax { 0 }, m_keyboardLast { 0 };
    SkScalar m_pendingBrightness { -1.f };
    std::unique_ptr<CZTimer> m_brightnessTimer;

    // Last: destroyed first, so no completion runs on a half destroyed object.
    CZBusWorker m_worker;
};

#endif // CONTROLS_H
