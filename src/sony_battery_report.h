#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>

namespace sony_battery {

// DualSense full input reports use a one-byte USB header or a two-byte Bluetooth header.
constexpr std::optional<int> dualSensePercent(std::span<const std::uint8_t> report, bool bluetooth) {
    if (bluetooth ? report.size() != 78 || report.front() != 0x31
                  : report.size() != 64 || report.front() != 0x01) return {};
    const auto status = report[bluetooth ? 54 : 53];
    const int level = status & 0x0f;
    const int charging = status >> 4;
    if (charging == 2) return 100;
    if (charging > 1 || level > 10) return {};
    return std::min(100, level * 10 + 5);
}

} // namespace sony_battery
