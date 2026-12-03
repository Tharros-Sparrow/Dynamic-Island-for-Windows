#include "bloody_receiver.h"

#include <cfgmgr32.h>
extern "C" {
#include <hidsdi.h>
}

#include <algorithm>
#include <cstdint>
#include <cwchar>
#include <cwctype>
#include <span>
#include <string>

namespace {

constexpr USHORT bloodyVendor = 0x09da;
constexpr USHORT bloodyReceiver = 0x5708;
constexpr USHORT telemetryPage = 0xff30;
constexpr BYTE inputReport = 7;
constexpr BYTE receiverStatusMessage = 7;
constexpr BYTE batteryMessage = 9;
constexpr BYTE wirelessStatusMessage = 0x1e;
constexpr ULONG featureReportSize = 72;
constexpr int adcMax = 1023;
constexpr ULONGLONG readingLifetime = 120000;
constexpr ULONGLONG reconnectDelay = 5000;
constexpr ULONGLONG telemetrySilence = 30000;
constexpr DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE;

// Thresholds for 1–100%, in tenths of a millivolt. Workshop 8 uses separate
// curves for discharge and charge with a 10 mV adjustment during charge.
constexpr std::array discharge{
    35372, 35803, 36147, 36384, 36490, 36544, 36579, 36605, 36627, 36645,
    36671, 36721, 36789, 36847, 36894, 36940, 36985, 37033, 37079, 37116,
    37149, 37180, 37207, 37238, 37270, 37302, 37336, 37371, 37401, 37430,
    37460, 37485, 37511, 37531, 37549, 37571, 37591, 37610, 37633, 37651,
    37674, 37695, 37717, 37742, 37766, 37791, 37815, 37843, 37871, 37899,
    37926, 37957, 37987, 38025, 38057, 38090, 38129, 38164, 38208, 38251,
    38295, 38344, 38396, 38453, 38512, 38575, 38640, 38709, 38774, 38838,
    38904, 38967, 39027, 39090, 39150, 39211, 39272, 39332, 39395, 39456,
    39516, 39577, 39641, 39705, 39772, 39840, 39909, 39981, 40058, 40132,
    40209, 40285, 40366, 40443, 40521, 40595, 40671, 40753, 40834, 40918
};
constexpr std::array charge{
    37616, 38033, 38361, 38584, 38675, 38714, 38734, 38745, 38752, 38756,
    38767, 38802, 38855, 38898, 38930, 38961, 38991, 39024, 39055, 39077,
    39096, 39111, 39124, 39139, 39157, 39175, 39194, 39213, 39228, 39243,
    39258, 39268, 39279, 39284, 39287, 39294, 39299, 39303, 39312, 39315,
    39323, 39329, 39336, 39346, 39356, 39365, 39375, 39388, 39401, 39414,
    39426, 39442, 39458, 39480, 39498, 39516, 39540, 39560, 39590, 39618,
    39646, 39681, 39717, 39760, 39804, 39852, 39903, 39956, 40006, 40056,
    40107, 40154, 40200, 40248, 40293, 40339, 40386, 40430, 40478, 40525,
    40569, 40616, 40665, 40714, 40766, 40820, 40874, 40931, 40992, 41051,
    41114, 41175, 41241, 41303, 41366, 41426, 41487, 41554, 41620, 41689
};
static_assert(discharge.size() == 100 && charge.size() == 100);
static_assert(std::ranges::is_sorted(discharge) && std::ranges::is_sorted(charge));

std::optional<int> batteryPercent(std::span<const BYTE> report, int& reference) {
    if (report.size() != 16 || report[0] != inputReport || report[1] != batteryMessage ||
        (report[6] & 0x0f) != 1) return {};

    const auto sample = std::uint32_t{report[2]} | (std::uint32_t{report[3]} << 8) |
                        (std::uint32_t{report[4]} << 16) | (std::uint32_t{report[5]} << 24);
    const int reportedReference = sample & adcMax;
    const int alternate = (sample >> 10) & adcMax;
    const int primary = (sample >> 20) & adcMax;
    // Zero and all ones mean that this packet does not carry a calibration value.
    const int calibration = reportedReference > 0 && reportedReference < adcMax ? reportedReference : reference;
    const int reading = primary ? primary : (alternate == adcMax ? 0 : alternate);
    if (!reading) return {};

    const bool charging = (sample & 0x80000000u) != 0;
    const bool charged = (sample & 0x40000000u) != 0;
    // Estimate with the 10-bit full scale until the mouse supplies a reference.
    const int divisor = calibration ? calibration : adcMax;
    const int voltage = (reading * 42000 + divisor / 2) / divisor;
    if (voltage < 25000 || voltage > 46000 || (charging && voltage < 33000)) return {};
    reference = calibration;
    if (charging && charged) return 100;
    const auto& thresholds = charging ? charge : discharge;
    const int percent = static_cast<int>(std::ranges::upper_bound(thresholds, voltage - (charging ? 100 : 0)) - thresholds.begin());
    return charging ? std::min(percent, 99) : percent;
}

bool isTelemetryDevice(HANDLE device) {
    HIDD_ATTRIBUTES attributes{};
    attributes.Size = sizeof(attributes);
    if (!HidD_GetAttributes(device, &attributes) || attributes.VendorID != bloodyVendor ||
        attributes.ProductID != bloodyReceiver) return false;
    PHIDP_PREPARSED_DATA descriptor{};
    if (!HidD_GetPreparsedData(device, &descriptor)) return false;
    HIDP_CAPS caps{};
    const auto status = HidP_GetCaps(descriptor, &caps);
    HidD_FreePreparsedData(descriptor);
    return status == HIDP_STATUS_SUCCESS && caps.UsagePage == telemetryPage &&
           (caps.Usage == 0x40 || caps.Usage == 0x41) && caps.InputReportByteLength == 16 &&
           caps.FeatureReportByteLength == featureReportSize;
}

std::array<BYTE, featureReportSize> telemetryCommand(BYTE message, std::size_t enableOffset) {
    std::array<BYTE, featureReportSize> report{};
    report[0] = inputReport;
    report[1] = message;
    report[enableOffset] = 1;
    return report;
}

} // namespace

BloodyReceiver::~BloodyReceiver() { close(); }

bool BloodyReceiver::open() {
    GUID interfaceId{};
    HidD_GetHidGuid(&interfaceId);
    ULONG size{};
    constexpr ULONG present = CM_GET_DEVICE_INTERFACE_LIST_PRESENT;
    if (CM_Get_Device_Interface_List_SizeW(&size, &interfaceId, nullptr, present) != CR_SUCCESS || size < 2) return false;
    std::wstring paths(size, L'\0');
    if (CM_Get_Device_Interface_ListW(&interfaceId, nullptr, paths.data(), size, present) != CR_SUCCESS) return false;
    for (const wchar_t* path = paths.c_str(); *path; path += std::wcslen(path) + 1) {
        std::wstring name(path);
        std::ranges::transform(name, name.begin(), [](wchar_t ch) { return static_cast<wchar_t>(std::towlower(ch)); });
        if (name.find(L"vid_09da&pid_5708") == std::wstring::npos) continue;

        const auto descriptor = CreateFileW(path, 0, share, nullptr, OPEN_EXISTING, 0, nullptr);
        if (descriptor == INVALID_HANDLE_VALUE) continue;
        const bool compatible = isTelemetryDevice(descriptor);
        CloseHandle(descriptor);
        if (!compatible) continue;

        const auto candidate = CreateFileW(path, GENERIC_READ, share, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        if (candidate == INVALID_HANDLE_VALUE) continue;
        ready_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (ready_) {
            device_ = candidate;
            path_ = path;
            requestAt_ = 0;
            return true;
        }
        CloseHandle(candidate);
    }
    return false;
}

void BloodyReceiver::close() {
    if (device_ != INVALID_HANDLE_VALUE) {
        if (pending_) {
            CancelIoEx(device_, &operation_);
            DWORD ignored{};
            GetOverlappedResult(device_, &operation_, &ignored, TRUE);
        }
        CloseHandle(device_);
        device_ = INVALID_HANDLE_VALUE;
    }
    if (ready_) {
        CloseHandle(ready_);
        ready_ = nullptr;
    }
    pending_ = false;
    path_.clear();
    reference_ = 0;
    percent_.reset();
}

void BloodyReceiver::observe(DWORD length, ULONGLONG now) {
    if (length != report_.size()) return;
    if (const auto percent = batteryPercent(report_, reference_)) {
        percent_ = percent;
        validUntil_ = now + readingLifetime;
        requestAt_ = now + telemetrySilence;
    }
}

void BloodyReceiver::requestTelemetry(bool restart) {
    // The feature exchange uses a separate handle from the active input read.
    const auto control = CreateFileW(path_.c_str(), GENERIC_READ | GENERIC_WRITE, share, nullptr,
                                     OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (control == INVALID_HANDLE_VALUE) return;
    if (restart) {
        std::array<BYTE, featureReportSize> status{inputReport, receiverStatusMessage};
        HidD_SetFeature(control, status.data(), featureReportSize);
    }
    auto wirelessStatus = telemetryCommand(wirelessStatusMessage, 2);
    auto battery = telemetryCommand(batteryMessage, 8);
    HidD_SetFeature(control, wirelessStatus.data(), featureReportSize);
    HidD_SetFeature(control, battery.data(), featureReportSize);
    CloseHandle(control);
}

std::optional<int> BloodyReceiver::poll() {
    const auto now = GetTickCount64();
    if (device_ == INVALID_HANDLE_VALUE) {
        if (now < reconnectAt_) return {};
        reconnectAt_ = now + reconnectDelay;
        if (!open()) return {};
    }

    for (int i = 0; i < 32; ++i) {
        DWORD length{};
        if (pending_) {
            if (!GetOverlappedResult(device_, &operation_, &length, FALSE)) {
                if (GetLastError() == ERROR_IO_INCOMPLETE) break;
                pending_ = false;
                close();
                return {};
            }
            pending_ = false;
        } else {
            ResetEvent(ready_);
            operation_ = {};
            operation_.hEvent = ready_;
            if (!ReadFile(device_, report_.data(), static_cast<DWORD>(report_.size()), &length, &operation_)) {
                if (GetLastError() == ERROR_IO_PENDING) {
                    pending_ = true;
                    break;
                }
                close();
                return {};
            }
        }
        observe(length, now);
    }
    if (now >= requestAt_) {
        const bool restart = requestAt_ != 0;
        requestAt_ = now + telemetrySilence;
        requestTelemetry(restart);
    }
    if (now >= validUntil_) percent_.reset();
    return percent_;
}
