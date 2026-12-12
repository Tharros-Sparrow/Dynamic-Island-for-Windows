#pragma once

#include "wireless_batteries.h"

#include <guiddef.h>
#include <stop_token>

struct SonyGamepadBattery {
    GUID container{};
    WirelessBattery battery;
};

std::vector<SonyGamepadBattery> readSonyGamepadBatteries(std::stop_token stop);
void appendVendorBatteries(std::vector<WirelessBattery>& batteries, std::stop_token stop);
