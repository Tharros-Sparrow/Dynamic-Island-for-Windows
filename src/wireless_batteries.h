#pragma once

#include <memory>
#include <string>
#include <vector>

enum class WirelessDeviceKind { Generic, Headphones, Mouse, Gamepad };
enum class BatteryCharge { Normal, Low, Critical };

constexpr BatteryCharge batteryCharge(int percent) {
    return percent < 20 ? BatteryCharge::Critical : percent < 30 ? BatteryCharge::Low : BatteryCharge::Normal;
}

struct WirelessBattery {
    std::wstring name;
    int percent{};
    bool approximate{};
    WirelessDeviceKind kind{WirelessDeviceKind::Generic};
    std::wstring id{};
    bool operator==(const WirelessBattery&) const = default;
};

class WirelessBatteries {
public:
    WirelessBatteries();
    ~WirelessBatteries();

    std::shared_ptr<const std::vector<WirelessBattery>> snapshot() const;
    void refresh();

private:
    struct State;
    std::unique_ptr<State> state_;
};
