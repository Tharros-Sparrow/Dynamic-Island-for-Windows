#include "vendor_batteries.h"
#include "bloody_osd.h"
#include "sony_battery_report.h"
#include "windows_resources.h"

#include <windows.h>
#include <cfgmgr32.h>
#include <objbase.h>
#include <oleauto.h>
#include <uiautomationclient.h>

extern "C" {
#include <hidsdi.h>
}

#include <algorithm>
#include <array>
#include <cwchar>
#include <cwctype>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

namespace {

constexpr std::wstring_view bloodyName = L"Bloody Mouse";
constexpr std::wstring_view arctisName = L"SteelSeries Arctis 9";
constexpr DEVPROPKEY instanceIdKey{{0x78c34fc8, 0x104a, 0x4aca, {0x9e, 0xa4, 0x52, 0x4d, 0x52, 0x99, 0x6e, 0x57}}, 256};
constexpr DEVPROPKEY containerKey{{0x8c7ed206, 0x3f8a, 0x4827, {0xb3, 0xab, 0xae, 0x9e, 0x1f, 0xae, 0xfc, 0x6c}}, 2};
constexpr GUID automationClass{0xe22ad333, 0xb25f, 0x460c, {0x83, 0xd0, 0x05, 0x81, 0x10, 0x73, 0x95, 0xc9}};
constexpr GUID automationInterface{0x34723aff, 0x0c9d, 0x49d0, {0x98, 0x96, 0x7a, 0xb5, 0x2d, 0xf8, 0xcd, 0x8a}};

std::wstring lowercase(std::wstring_view value) {
    std::wstring result(value);
    std::ranges::transform(result, result.begin(), [](wchar_t ch) { return static_cast<wchar_t>(std::towlower(ch)); });
    return result;
}

std::wstring_view trim(std::wstring_view value) {
    while (!value.empty() && std::iswspace(value.front())) value.remove_prefix(1);
    while (!value.empty() && std::iswspace(value.back())) value.remove_suffix(1);
    return value;
}

std::optional<int> percentText(std::wstring_view value, bool namedBatteryField) {
    value = trim(value);
    if (value.empty() || value.size() > 100) return {};
    const bool requirePercentSign = !namedBatteryField;
    for (const std::wstring_view prefix : {L"battery level", L"battery charge", L"battery life", L"mouse battery",
                                          L"remaining charge", L"remaining", L"battery", L"уровень заряда",
                                          L"заряд батареи", L"заряд мыши", L"заряд", L"осталось"}) {
        if (value.size() > prefix.size() && CompareStringOrdinal(value.data(), static_cast<int>(prefix.size()),
                prefix.data(), static_cast<int>(prefix.size()), TRUE) == CSTR_EQUAL &&
            (value[prefix.size()] == L':' || std::iswspace(value[prefix.size()]))) {
            value = trim(value.substr(prefix.size()));
            if (value.starts_with(L':')) value = trim(value.substr(1));
            namedBatteryField = true;
            break;
        }
    }
    if (!namedBatteryField || (requirePercentSign && !value.ends_with(L'%'))) return {};
    if (value.ends_with(L'%')) value = trim(value.substr(0, value.size() - 1));
    if (value.empty() || value.size() > 3) return {};
    int number = 0;
    for (const wchar_t ch : value) {
        if (ch < L'0' || ch > L'9') return {};
        number = number * 10 + ch - L'0';
    }
    if (number > 100) return {};
    return number;
}

struct VendorWindows {
    std::vector<HWND> bloody;
    HWND steel{};
};

BOOL CALLBACK findVendorWindow(HWND window, LPARAM data) {
    if (!IsWindowVisible(window) || IsIconic(window)) return TRUE;
    wchar_t windowClass[64]{};
    GetClassNameW(window, windowClass, static_cast<int>(std::size(windowClass)));
    if (_wcsicmp(windowClass, bloodyStatusClass) == 0) return TRUE;
    auto& found = *reinterpret_cast<VendorWindows*>(data);
    DWORD pid{};
    GetWindowThreadProcessId(window, &pid);
    const WinHandle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid));
    wchar_t image[MAX_PATH]{};
    DWORD length = MAX_PATH;
    if (!process || !QueryFullProcessImageNameW(process.get(), 0, image, &length)) return TRUE;
    const auto* file = std::wcsrchr(image, L'\\');
    if (!file) return TRUE;
    ++file;
    if (isBloodyProgram(std::wstring_view(image, length))) found.bloody.push_back(window);
    if (!found.steel && !GetWindow(window, GW_OWNER) && (_wcsicmp(file, L"SteelSeriesGGClient.exe") == 0 ||
                                                      _wcsicmp(file, L"SteelSeriesGG.exe") == 0)) found.steel = window;
    return TRUE;
}

std::wstring cachedText(IUIAutomationElement& element, PROPERTYID property) {
    VARIANT value{};
    std::wstring result;
    if (SUCCEEDED(element.GetCachedPropertyValue(property, &value)) && value.vt == VT_BSTR && value.bstrVal) {
        result.assign(value.bstrVal, SysStringLen(value.bstrVal));
    }
    VariantClear(&value);
    return result;
}

bool offscreen(IUIAutomationElement& element) {
    VARIANT value{};
    const bool hidden = SUCCEEDED(element.GetCachedPropertyValue(UIA_IsOffscreenPropertyId, &value)) &&
                        value.vt == VT_BOOL && value.boolVal == VARIANT_TRUE;
    VariantClear(&value);
    return hidden;
}

bool onGuardBatteryLabel(const RECT& bounds, const RECT& client) {
    // Both Bloody versions use the 867 x 559 Guard layout, with minor shifts between languages.
    const LONG width = client.right - client.left;
    const LONG height = client.bottom - client.top;
    if (width <= 0 || height <= 0 || bounds.left >= bounds.right || bounds.top >= bounds.bottom ||
        std::abs(width * 559 - height * 867) > 24 * height) return false;
    const auto x = (bounds.left + (bounds.right - bounds.left) / 2 - client.left) * 867 / width;
    const auto y = (bounds.top + (bounds.bottom - bounds.top) / 2 - client.top) * 559 / height;
    return x >= 548 && x <= 661 && y >= 124 && y <= 215;
}

void addCandidate(std::optional<int> value, std::optional<int>& result, bool& ambiguous) {
    if (!value) return;
    if (result && result != value) ambiguous = true;
    result = value;
}

std::optional<int> appBattery(IUIAutomation2& automation, HWND window, bool bloody, std::stop_token stop) {
    if (!window || stop.stop_requested()) return {};
    auto root = acquireCom<IUIAutomationElement>([&](auto out) { return automation.ElementFromHandle(window, out); });
    auto cache = acquireCom<IUIAutomationCacheRequest>([&](auto out) { return automation.CreateCacheRequest(out); });
    auto filter = acquireCom<IUIAutomationCondition>([&](auto out) { return automation.CreateTrueCondition(out); });
    if (!root || !cache || !filter) return {};
    for (PROPERTYID property : {UIA_NamePropertyId, UIA_AutomationIdPropertyId, UIA_ValueValuePropertyId, UIA_HelpTextPropertyId,
                                UIA_IsOffscreenPropertyId, UIA_BoundingRectanglePropertyId}) {
        if (FAILED(cache->AddProperty(property))) return {};
    }
    if (FAILED(cache->put_AutomationElementMode(AutomationElementMode_None))) return {};
    auto elements = acquireCom<IUIAutomationElementArray>([&](auto out) {
        return root->FindAllBuildCache(TreeScope_Descendants, filter.get(), cache.get(), out);
    });
    int count{};
    if (!elements || FAILED(elements->get_Length(&count))) return {};

    RECT client{};
    POINT origin{};
    if (bloody && GetClientRect(window, &client) && ClientToScreen(window, &origin)) {
        OffsetRect(&client, origin.x, origin.y);
    }
    std::optional<int> result;
    std::optional<int> guardResult;
    bool ambiguous = false;
    bool ambiguousGuard = false;
    for (int i = 0; i < count && !stop.stop_requested(); ++i) {
        auto element = acquireCom<IUIAutomationElement>([&](auto out) { return elements->GetElement(i, out); });
        if (!element || offscreen(*element)) continue;
        const auto name = cachedText(*element, UIA_NamePropertyId);
        const auto id = cachedText(*element, UIA_AutomationIdPropertyId);
        const bool knownField = bloody && (id == L"lb_BatteryValue_Guard" || name == L"lb_BatteryValue_Guard");
        std::wstring_view label(name);
        if (!bloody) {
            const auto folded = lowercase(label);
            constexpr std::wstring_view model = L"arctis 9";
            const auto offset = folded.find(model);
            if (offset == std::wstring::npos) continue;
            label = label.substr(offset + model.size());
            if (!label.empty() && !std::iswspace(label.front()) && label.front() != L':' &&
                label.front() != L',' && label.front() != L'–') continue;
            label = trim(label);
            if (label.starts_with(L':') || label.starts_with(L',') || label.starts_with(L'–')) label.remove_prefix(1);
        }
        auto charge = percentText(label, knownField);
        const auto value = cachedText(*element, UIA_ValueValuePropertyId);
        if (!charge) charge = percentText(value, knownField);
        if (!charge) charge = percentText(cachedText(*element, UIA_HelpTextPropertyId), knownField);
        if (knownField && charge) return charge;
        addCandidate(charge, result, ambiguous);

        RECT bounds{};
        if (bloody && SUCCEEDED(element->get_CachedBoundingRectangle(&bounds)) && onGuardBatteryLabel(bounds, client)) {
            // Some versions expose the number as a separate label without the battery caption.
            if (!charge && trim(label).ends_with(L'%')) charge = percentText(label, true);
            if (!charge && trim(value).ends_with(L'%')) charge = percentText(value, true);
            addCandidate(charge, guardResult, ambiguousGuard);
        }
    }
    if (stop.stop_requested()) return {};
    if (guardResult && !ambiguousGuard) return guardResult;
    return ambiguous ? std::nullopt : result;
}

DWORD waitForHid(HANDLE device, OVERLAPPED& operation, BOOL finished, DWORD count, DWORD timeout) {
    if (finished) return count;
    if (GetLastError() != ERROR_IO_PENDING) return 0;
    if (WaitForSingleObject(operation.hEvent, timeout) == WAIT_OBJECT_0) {
        return GetOverlappedResult(device, &operation, &count, FALSE) ? count : 0;
    }
    CancelIoEx(device, &operation);
    // The driver can still use the caller's buffers until cancellation completes.
    GetOverlappedResult(device, &operation, &count, TRUE);
    return 0;
}

std::wstring presentHidPaths() {
    GUID hid{};
    HidD_GetHidGuid(&hid);
    ULONG size{};
    constexpr ULONG present = CM_GET_DEVICE_INTERFACE_LIST_PRESENT;
    if (CM_Get_Device_Interface_List_SizeW(&size, &hid, nullptr, present) != CR_SUCCESS || size < 2) return {};
    std::wstring paths(size, L'\0');
    if (CM_Get_Device_Interface_ListW(&hid, nullptr, paths.data(), size, present) != CR_SUCCESS) return {};
    return paths;
}

GUID hidContainer(const wchar_t* path) {
    wchar_t instance[MAX_DEVICE_ID_LEN]{};
    DEVPROPTYPE type{};
    ULONG size = sizeof(instance);
    if (CM_Get_Device_Interface_PropertyW(path, &instanceIdKey, &type, reinterpret_cast<BYTE*>(instance), &size, 0) != CR_SUCCESS ||
        type != DEVPROP_TYPE_STRING) return {};
    DEVINST node{};
    if (CM_Locate_DevNodeW(&node, instance, CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS) return {};
    GUID container{};
    size = sizeof(container);
    if (CM_Get_DevNode_PropertyW(node, &containerKey, &type, reinterpret_cast<BYTE*>(&container), &size, 0) != CR_SUCCESS ||
        type != DEVPROP_TYPE_GUID) return {};
    return container;
}

std::optional<int> readDualSensePercent(HANDLE device, const HIDP_CAPS& caps, bool bluetooth, std::stop_token stop) {
    if (caps.InputReportByteLength != (bluetooth ? 78 : 64) || stop.stop_requested()) return {};
    const WinHandle event(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    if (!event) return {};
    bool fullBluetoothReport = false;
    const auto read = [&]() {
        std::array<BYTE, 78> report{};
        ResetEvent(event.get());
        OVERLAPPED operation{};
        operation.hEvent = event.get();
        DWORD count{};
        const BOOL received = ReadFile(device, report.data(), caps.InputReportByteLength, &count, &operation);
        const DWORD length = waitForHid(device, operation, received, count, 150);
        fullBluetoothReport = bluetooth && length == report.size() && report.front() == 0x31;
        return sony_battery::dualSensePercent(std::span(report).first(length), bluetooth);
    };

    if (const auto percent = read(); percent || !bluetooth || fullBluetoothReport || stop.stop_requested()) return percent;
    if (!caps.FeatureReportByteLength || caps.FeatureReportByteLength > 1024) return {};
    // Reading the firmware feature also enables full Bluetooth reports on a DualSense in basic mode.
    std::vector<BYTE> firmware(caps.FeatureReportByteLength);
    firmware.front() = 0x20;
    if (!HidD_GetFeature(device, firmware.data(), caps.FeatureReportByteLength)) return {};
    for (int attempt = 0; attempt < 4 && !stop.stop_requested(); ++attempt) {
        if (const auto percent = read(); percent || fullBluetoothReport) return percent;
    }
    return {};
}

std::optional<SonyGamepadBattery> readSonyGamepad(const wchar_t* path, bool bluetooth, std::stop_token stop) {
    const HANDLE raw = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                   OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    if (raw == INVALID_HANDLE_VALUE) return {};
    const WinHandle device(raw);
    HIDD_ATTRIBUTES attributes{};
    attributes.Size = sizeof(attributes);
    if (!HidD_GetAttributes(raw, &attributes) || attributes.VendorID != 0x054c ||
        (attributes.ProductID != 0x0ce6 && attributes.ProductID != 0x0df2)) return {};
    PHIDP_PREPARSED_DATA descriptor{};
    if (!HidD_GetPreparsedData(raw, &descriptor)) return {};
    HIDP_CAPS caps{};
    const auto status = HidP_GetCaps(descriptor, &caps);
    HidD_FreePreparsedData(descriptor);
    if (status != HIDP_STATUS_SUCCESS || caps.UsagePage != 1 || caps.Usage != 5) return {};
    const auto percent = readDualSensePercent(raw, caps, bluetooth, stop);
    if (!percent) return {};
    const auto container = hidContainer(path);
    wchar_t containerId[39]{};
    if (container != GUID{}) StringFromGUID2(container, containerId, static_cast<int>(std::size(containerId)));
    const auto* name = attributes.ProductID == 0x0df2 ? L"Sony DualSense Edge" : L"Sony DualSense";
    return SonyGamepadBattery{container, {name, *percent, *percent < 100, WirelessDeviceKind::Gamepad,
                                           *containerId ? containerId : path}};
}

std::optional<int> arctisPercent(std::span<const BYTE> report) {
    // Windows includes an empty report ID for this collection.
    if (report.size() == 65 && report.front() == 0) report = report.subspan(1);
    if (report.size() != 64 || report[0] != 0xaa || report[1] != 0x01) return {};
    // Arctis 9 reports a raw level. Use the range measured for the upstream HID driver.
    constexpr int low = 0x68;
    constexpr int high = 0x9d;
    return (std::clamp<int>(report[3], low, high) - low) * 100 / (high - low);
}

std::optional<int> readArctisReceiver(const wchar_t* path, std::stop_token stop) {
    const auto raw = CreateFileW(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                 OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    if (raw == INVALID_HANDLE_VALUE) return {};
    const WinHandle device(raw);
    HIDD_ATTRIBUTES attributes{};
    attributes.Size = sizeof(attributes);
    if (!HidD_GetAttributes(raw, &attributes) || attributes.VendorID != 0x1038 || attributes.ProductID != 0x12c2) return {};

    PHIDP_PREPARSED_DATA descriptor{};
    if (!HidD_GetPreparsedData(raw, &descriptor)) return {};
    HIDP_CAPS caps{};
    const auto status = HidP_GetCaps(descriptor, &caps);
    HidD_FreePreparsedData(descriptor);
    if (status != HIDP_STATUS_SUCCESS || caps.UsagePage != 0xffc0 || caps.OutputReportByteLength != 65 ||
        caps.InputReportByteLength != 65 || stop.stop_requested()) return {};

    const WinHandle event(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    if (!event) return {};
    std::array<BYTE, 65> request{};
    request[1] = 0x20; // The battery-status request used by SteelSeries Engine for Arctis 9.
    OVERLAPPED operation{};
    operation.hEvent = event.get();
    DWORD count{};
    const BOOL written = WriteFile(raw, request.data(), static_cast<DWORD>(request.size()), &count, &operation);
    if (waitForHid(raw, operation, written, count, 350) != request.size()) return {};

    const auto deadline = GetTickCount64() + 700;
    auto now = GetTickCount64();
    while (!stop.stop_requested() && now < deadline) {
        ResetEvent(event.get());
        OVERLAPPED read{};
        read.hEvent = event.get();
        std::array<BYTE, 65> report{};
        count = 0;
        const BOOL received = ReadFile(raw, report.data(), static_cast<DWORD>(report.size()), &count, &read);
        const DWORD size = waitForHid(raw, read, received, count, static_cast<DWORD>(deadline - now));
        if (!size) return {};
        if (const auto percent = arctisPercent(std::span(report).first(size))) return percent;
        if (report[0] == 0 && report[1] == 0xaa && report[2] == 0x03) return {};
        now = GetTickCount64();
    }
    return {};
}

std::optional<int> arctisReceiverBattery(std::stop_token stop) {
    const auto paths = presentHidPaths();
    for (const wchar_t* path = paths.c_str(); *path && !stop.stop_requested(); path += std::wcslen(path) + 1) {
        if (lowercase(path).find(L"vid_1038&pid_12c2") == std::wstring::npos) continue;
        if (const auto percent = readArctisReceiver(path, stop)) return percent;
    }
    return {};
}

} // namespace

std::vector<SonyGamepadBattery> readSonyGamepadBatteries(std::stop_token stop) {
    std::vector<SonyGamepadBattery> result;
    const auto paths = presentHidPaths();
    for (const wchar_t* path = paths.c_str(); *path && !stop.stop_requested(); path += std::wcslen(path) + 1) {
        const auto id = lowercase(path);
        const bool bluetooth = id.find(L"vid&0002054c_pid&0ce6") != id.npos || id.find(L"vid&0002054c_pid&0df2") != id.npos;
        if (!bluetooth && id.find(L"vid_054c&pid_0ce6") == id.npos && id.find(L"vid_054c&pid_0df2") == id.npos) continue;
        if (auto battery = readSonyGamepad(path, bluetooth, stop)) {
            if (std::ranges::none_of(result, [&](const auto& entry) { return entry.battery.id == battery->battery.id; })) {
                result.push_back(std::move(*battery));
            }
        }
    }
    return result;
}

void appendVendorBatteries(std::vector<WirelessBattery>& batteries, std::stop_token stop) {
    if (stop.stop_requested()) return;
    const auto find = [&](std::wstring_view name) {
        return std::ranges::find_if(batteries, [&](const WirelessBattery& battery) {
            return lowercase(battery.name).find(name) != std::wstring::npos;
        });
    };
    const auto arctis = find(L"arctis 9");
    const bool arctisKnown = arctis != batteries.end();
    if (arctisKnown) arctis->kind = WirelessDeviceKind::Headphones;
    const auto bloody = find(L"bloody mouse");
    const bool bloodyKnown = bloody != batteries.end();
    if (bloodyKnown) bloody->kind = WirelessDeviceKind::Mouse;
    VendorWindows windows;
    EnumWindows(findVendorWindow, reinterpret_cast<LPARAM>(&windows));
    if ((!bloodyKnown && !windows.bloody.empty()) || (windows.steel && !arctisKnown)) {
        const auto automation = acquireCom<IUIAutomation2>([](auto out) {
            return CoCreateInstance(automationClass, nullptr, CLSCTX_INPROC_SERVER, automationInterface,
                                    reinterpret_cast<void**>(out));
        });
        if (automation) {
            automation->put_ConnectionTimeout(350);
            automation->put_TransactionTimeout(500);
            if (!bloodyKnown) {
                for (const auto window : windows.bloody) {
                    if (const auto percent = appBattery(*automation, window, true, stop)) {
                        batteries.push_back({std::wstring(bloodyName), *percent, false, WirelessDeviceKind::Mouse});
                        break;
                    }
                }
            }
            if (!arctisKnown) {
                if (const auto percent = appBattery(*automation, windows.steel, false, stop)) {
                    batteries.push_back({std::wstring(arctisName), *percent, false, WirelessDeviceKind::Headphones});
                    return;
                }
            }
        }
    }
    if (!arctisKnown && !stop.stop_requested()) {
        if (const auto percent = arctisReceiverBattery(stop)) {
            batteries.push_back({std::wstring(arctisName), *percent, true, WirelessDeviceKind::Headphones});
        }
    }
}
