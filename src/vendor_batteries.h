#pragma once

#include "wireless_batteries.h"

#include <stop_token>

void appendVendorBatteries(std::vector<WirelessBattery>& batteries, std::stop_token stop);
