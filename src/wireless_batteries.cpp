#include "wireless_batteries.h"
#include "windows_resources.h"

#include "bloody_osd.h"
#include "bloody_receiver.h"
#include "vendor_batteries.h"
#include "winrt_abi.h"

#include <asyncinfo.h>
#include <bluetoothapis.h>
#include <bluetoothleapis.h>
#include <cfgmgr32.h>
#include <roapi.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cwchar>
#include <iterator>
#include <mutex>
#include <string_view>
#include <thread>
#include <utility>

namespace {

using namespace std::chrono_literals;
using winrt_abi::AsyncOperation;

constexpr GUID bleStaticsId{0xc8cf1a19, 0xf0b6, 0x4bf0, {0x86, 0x89, 0x41, 0x30, 0x3d, 0xe2, 0xd9, 0xf4}};
constexpr GUID bleInterface{0x781aee18, 0x7733, 0x4ce4, {0xad, 0xd0, 0x91, 0xf4, 0x1c, 0x67, 0xb5, 0x92}};
constexpr DEVPROPKEY containerKey{{0x8c7ed206, 0x3f8a, 0x4827, {0xb3, 0xab, 0xae, 0x9e, 0x1f, 0xae, 0xfc, 0x6c}}, 2};
constexpr DEVPROPKEY batteryKey{{0x49cd1f76, 0x5626, 0x4b17, {0xa4, 0xe8, 0x18, 0xb4, 0xaa, 0x1a, 0x22, 0x13}}, 10};
constexpr GUID deviceNameFormat{0xa45c254e, 0xdf1c, 0x4efd, {0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0}};
constexpr DEVPROPKEY friendlyNameKey{deviceNameFormat, 14};
constexpr DEVPROPKEY descriptionKey{deviceNameFormat, 2};
// Windows also publishes a battery value on some Classic Bluetooth profile nodes.
constexpr DEVPROPKEY bluetoothBatteryKey{{0x104ea319, 0x6ee2, 0x4701, {0xbd, 0x47, 0x8d, 0xdb, 0xf4, 0x25, 0xbb, 0xe5}}, 2};
constexpr int unknownPercent = -1;

} // namespace

namespace bluetooth_abi {

enum class ConnectionStatus : INT32 { Disconnected, Connected };

// Interface prefixes from windows.devices.bluetooth.idl for both Windows toolchains.
struct BleDevice : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_DeviceId(HSTRING*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Name(HSTRING*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_GattServices(IInspectable**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ConnectionStatus(ConnectionStatus*) = 0;
};

struct BleStatics : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE FromIdAsync(HSTRING, winrt_abi::AsyncOperation<BleDevice*>**) = 0;
    virtual HRESULT STDMETHODCALLTYPE FromBluetoothAddressAsync(UINT64, winrt_abi::AsyncOperation<BleDevice*>**) = 0;
};

} // namespace bluetooth_abi

namespace {

using bluetooth_abi::BleDevice;
using bluetooth_abi::BleStatics;
using bluetooth_abi::ConnectionStatus;

ComPtr<BleStatics> bluetoothLe() {
    constexpr wchar_t name[] = L"Windows.Devices.Bluetooth.BluetoothLEDevice";
    HSTRING_HEADER header{};
    HSTRING runtimeClass{};
    if (FAILED(WindowsCreateStringReference(name, static_cast<UINT32>(std::size(name) - 1), &header, &runtimeClass))) return {};
    return acquireCom<BleStatics>([&](auto** output) {
        return RoGetActivationFactory(runtimeClass, bleStaticsId, reinterpret_cast<void**>(output));
    });
}

ComPtr<BleDevice> connectedLeDevice(BleStatics& factory, UINT64 address, std::stop_token stop) {
    const auto request = acquireCom<AsyncOperation<BleDevice*>>([&](auto** output) {
        return factory.FromBluetoothAddressAsync(address, output);
    });
    if (!request) return {};
    const auto info = acquireCom<IAsyncInfo>([&](auto** output) { return request->QueryInterface(IID_PPV_ARGS(output)); });
    if (!info) return {};
    const auto until = std::chrono::steady_clock::now() + 1200ms;
    while (!stop.stop_requested() && std::chrono::steady_clock::now() < until) {
        AsyncStatus status{};
        if (FAILED(info->get_Status(&status))) return {};
        if (status == AsyncStatus::Completed) {
            auto device = acquireCom<BleDevice>([&](auto** output) { return request->GetResults(output); });
            ConnectionStatus connected{};
            if (device && SUCCEEDED(device->get_ConnectionStatus(&connected)) && connected == ConnectionStatus::Connected) {
                return device;
            }
            return {};
        }
        if (status != AsyncStatus::Started) return {};
        std::this_thread::sleep_for(40ms);
    }
    info->Cancel();
    return {};
}

std::wstring bluetoothName(BleDevice& device) {
    HSTRING value{};
    const auto result = device.get_Name(&value);
    const HString handle(value);
    if (FAILED(result) || !handle) return {};
    UINT32 length{};
    const auto* data = WindowsGetStringRawBuffer(handle.get(), &length);
    return data ? std::wstring(data, length) : std::wstring{};
}

std::wstring addressText(UINT64 address) {
    wchar_t result[13]{};
    swprintf(result, std::size(result), L"%012llX", static_cast<unsigned long long>(address & 0xFFFFFFFFFFFFull));
    return result;
}

UINT64 nodeAddress(std::wstring_view id) {
    const auto start = id.find(L"\\DEV_");
    if (start == std::wstring_view::npos || id.size() < start + 5 + 12) return 0;
    UINT64 address{};
    for (const wchar_t digit : id.substr(start + 5, 12)) {
        const int value = digit >= L'0' && digit <= L'9' ? digit - L'0' :
                          digit >= L'A' && digit <= L'F' ? digit - L'A' + 10 : -1;
        if (value < 0) return 0;
        address = address * 16 + value;
    }
    return address;
}

struct Endpoint {
    GUID container{};
    std::wstring address;
    std::wstring name;
    int percent{unknownPercent};
    wchar_t* bleInstance{};
    WirelessDeviceKind kind{WirelessDeviceKind::Generic};
};

std::vector<Endpoint> classicDevices() {
    std::vector<Endpoint> connected;
    BLUETOOTH_DEVICE_SEARCH_PARAMS search{};
    search.dwSize = sizeof(search);
    search.fReturnConnected = TRUE;
    BLUETOOTH_DEVICE_INFO info{};
    info.dwSize = sizeof(info);
    const auto found = BluetoothFindFirstDevice(&search, &info);
    if (!found) return connected;
    do {
        if (!info.fConnected) continue;
        const auto deviceClass = info.ulClassofDevice;
        const auto minor = GET_COD_MINOR(deviceClass);
        const bool headphones = GET_COD_MAJOR(deviceClass) == COD_MAJOR_AUDIO &&
            (minor == COD_AUDIO_MINOR_HEADSET || minor == COD_AUDIO_MINOR_HEADPHONES || minor == COD_AUDIO_MINOR_HANDS_FREE);
        connected.push_back({{}, addressText(info.Address.ullLong), info.szName, unknownPercent, nullptr,
                             headphones ? WirelessDeviceKind::Headphones : WirelessDeviceKind::Generic});
    } while (BluetoothFindNextDevice(found, &info));
    BluetoothFindDeviceClose(found);
    return connected;
}

bool batteryUuid(const BTH_LE_UUID& uuid, USHORT id) {
    const GUID full{id, 0, 0x1000, {0x80, 0, 0, 0x80, 0x5f, 0x9b, 0x34, 0xfb}};
    return uuid.IsShortUuid ? uuid.Value.ShortUuid == id : uuid.Value.LongUuid == full;
}

int gattBattery(HANDLE device, std::stop_token stop) {
    USHORT count{};
    if (BluetoothGATTGetServices(device, 0, nullptr, &count, BLUETOOTH_GATT_FLAG_NONE) != HRESULT_FROM_WIN32(ERROR_MORE_DATA) ||
        count == 0 || count > 256) return unknownPercent;
    std::vector<BTH_LE_GATT_SERVICE> services(count);
    if (FAILED(BluetoothGATTGetServices(device, count, services.data(), &count, BLUETOOTH_GATT_FLAG_NONE))) return unknownPercent;

    int percent = unknownPercent;
    for (auto& service : services) {
        if (stop.stop_requested()) break;
        if (!batteryUuid(service.ServiceUuid, 0x180f)) continue;
        USHORT length{};
        if (BluetoothGATTGetCharacteristics(device, &service, 0, nullptr, &length, BLUETOOTH_GATT_FLAG_NONE) !=
            HRESULT_FROM_WIN32(ERROR_MORE_DATA) || length == 0 || length > 64) continue;
        std::vector<BTH_LE_GATT_CHARACTERISTIC> characteristics(length);
        if (FAILED(BluetoothGATTGetCharacteristics(device, &service, length, characteristics.data(), &length,
                                                    BLUETOOTH_GATT_FLAG_NONE))) continue;
        for (auto& characteristic : characteristics) {
            if (stop.stop_requested()) break;
            if (!characteristic.IsReadable || !batteryUuid(characteristic.CharacteristicUuid, 0x2a19)) continue;
            BTH_LE_GATT_CHARACTERISTIC_VALUE value{};
            USHORT required{};
            if (SUCCEEDED(BluetoothGATTGetCharacteristicValue(device, &characteristic, sizeof(value), &value, &required,
                                                               BLUETOOTH_GATT_FLAG_NONE)) &&
                value.DataSize == 1 && value.Data[0] <= 100) {
                percent = percent == unknownPercent ? value.Data[0] : std::min(percent, static_cast<int>(value.Data[0]));
            }
        }
    }
    return percent;
}

int gattBattery(wchar_t* instance, std::stop_token stop) {
    auto interfaceId = bleInterface;
    ULONG size{};
    if (CM_Get_Device_Interface_List_SizeW(&size, &interfaceId, instance, CM_GET_DEVICE_INTERFACE_LIST_PRESENT) != CR_SUCCESS ||
        size < 2) return unknownPercent;
    std::wstring paths(size, L'\0');
    if (CM_Get_Device_Interface_ListW(&interfaceId, instance, paths.data(), size, CM_GET_DEVICE_INTERFACE_LIST_PRESENT) !=
        CR_SUCCESS) return unknownPercent;
    for (const wchar_t* path = paths.c_str(); *path && !stop.stop_requested(); path += wcslen(path) + 1) {
        const HANDLE device = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                         OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (device == INVALID_HANDLE_VALUE) continue;
        const int percent = gattBattery(device, stop);
        CloseHandle(device);
        if (percent != unknownPercent) return percent;
    }
    return unknownPercent;
}

template<class T>
bool deviceProperty(DEVINST node, const DEVPROPKEY& key, DEVPROPTYPE expected, T& value) {
    DEVPROPTYPE type{};
    ULONG size = sizeof(value);
    return CM_Get_DevNode_PropertyW(node, &key, &type, reinterpret_cast<BYTE*>(&value), &size, 0) == CR_SUCCESS &&
           type == expected && size == sizeof(value);
}

int windowsBattery(DEVINST node, bool bluetooth) {
    BYTE charge{};
    if (bluetooth && deviceProperty(node, bluetoothBatteryKey, DEVPROP_TYPE_BYTE, charge) && charge <= 100) return charge;
    if (deviceProperty(node, batteryKey, DEVPROP_TYPE_BYTE, charge) && charge <= 100) return charge;
    return unknownPercent;
}

bool connectedByUsb(DEVINST node, std::wstring_view id) {
    if (id.starts_with(L"USB\\")) return true;
    DEVINST parent{};
    while (CM_Get_Parent(&parent, node, 0) == CR_SUCCESS) {
        wchar_t instance[MAX_DEVICE_ID_LEN]{};
        if (CM_Get_Device_IDW(parent, instance, MAX_DEVICE_ID_LEN, 0) != CR_SUCCESS) break;
        const std::wstring_view parentId(instance);
        if (parentId.starts_with(L"USB\\")) return true;
        if (parentId.starts_with(L"BTH")) return false;
        node = parent;
    }
    return false;
}

std::wstring deviceName(DEVINST node) {
    for (const auto& key : {friendlyNameKey, descriptionKey}) {
        wchar_t value[256]{};
        ULONG size = sizeof(value);
        DEVPROPTYPE type{};
        if (CM_Get_DevNode_PropertyW(node, &key, &type, reinterpret_cast<BYTE*>(value), &size, 0) == CR_SUCCESS &&
            type == DEVPROP_TYPE_STRING && value[0] != L'\0') {
            return value;
        }
    }
    return {};
}

std::vector<WirelessBattery> readBatteries(std::stop_token stop) {
    auto endpoints = classicDevices();
    std::vector<Endpoint> usb;
    ULONG size{};
    constexpr ULONG present = CM_GETIDLIST_FILTER_PRESENT;
    if (CM_Get_Device_ID_List_SizeW(&size, nullptr, present) != CR_SUCCESS || size < 2) return {};
    std::wstring list(size, L'\0');
    if (CM_Get_Device_ID_ListW(nullptr, list.data(), size, present) != CR_SUCCESS) return {};

    struct Node { std::wstring id; GUID container; int percent; };
    struct LeNode { wchar_t* path; DEVINST node; UINT64 address; GUID container; int percent; };
    std::vector<Node> bluetoothNodes;
    std::vector<LeNode> leNodes;
    for (wchar_t* path = list.data(); *path && !stop.stop_requested(); path += wcslen(path) + 1) {
        std::wstring id(path);
        for (auto& ch : id) {
            if (ch >= L'a' && ch <= L'z') ch -= L'a' - L'A';
        }
        const bool bluetooth = id.starts_with(L"BTH");
        if (!bluetooth && !id.starts_with(L"HID\\") && !id.starts_with(L"USB\\")) continue;
        DEVINST node{};
        if (CM_Locate_DevNodeW(&node, path, CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS) continue;
        const int percent = windowsBattery(node, bluetooth);
        GUID container{};
        deviceProperty(node, containerKey, DEVPROP_TYPE_GUID, container);

        if (!bluetooth) {
            if (percent == unknownPercent || !connectedByUsb(node, id)) continue;
            const auto existing = std::ranges::find(usb, container, &Endpoint::container);
            if (container == GUID{} || existing == usb.end()) usb.push_back({container, std::move(id), deviceName(node), percent});
            continue;
        }

        if (id.starts_with(L"BTHENUM\\DEV_") && container != GUID{}) {
            const auto existing = std::ranges::find(endpoints, addressText(nodeAddress(id)), &Endpoint::address);
            if (existing != endpoints.end()) existing->container = container;
        } else if (id.starts_with(L"BTHLE\\DEV_")) {
            const auto address = nodeAddress(id);
            if (address) leNodes.push_back({path, node, address, container, percent});
        }
        if (percent != unknownPercent) bluetoothNodes.push_back({std::move(id), container, percent});
    }

    const auto ble = leNodes.empty() || stop.stop_requested() ? ComPtr<BleStatics>{} : bluetoothLe();
    for (const auto& node : leNodes) {
        if (!ble || stop.stop_requested()) break;
        const auto device = connectedLeDevice(*ble, node.address, stop);
        if (!device) continue;
        const auto address = addressText(node.address);
        const auto existing = std::ranges::find_if(endpoints, [&](const Endpoint& endpoint) {
            return (node.container != GUID{} && endpoint.container == node.container) || endpoint.address == address;
        });
        if (existing == endpoints.end()) {
            auto name = bluetoothName(*device);
            if (name.empty()) name = deviceName(node.node);
            endpoints.push_back({node.container, address, std::move(name), node.percent, node.path});
        } else {
            existing->bleInstance = node.path;
            if (existing->container == GUID{}) existing->container = node.container;
            if (existing->percent == unknownPercent) existing->percent = node.percent;
        }
    }

    auto gamepads = readSonyGamepadBatteries(stop);
    const auto hasSonyReading = [&](const Endpoint& endpoint) {
        return endpoint.container != GUID{} && std::ranges::find(gamepads, endpoint.container, &SonyGamepadBattery::container) != gamepads.end();
    };
    std::vector<WirelessBattery> result;
    for (auto& endpoint : usb) {
        if (hasSonyReading(endpoint)) continue;
        const auto existing = std::ranges::find(endpoints, endpoint.container, &Endpoint::container);
        if (endpoint.container == GUID{} || existing == endpoints.end()) {
            result.push_back({std::move(endpoint.name), endpoint.percent, false, endpoint.kind, std::move(endpoint.address)});
        } else if (existing->percent == unknownPercent) {
            existing->percent = endpoint.percent;
        }
    }
    for (auto& endpoint : endpoints) {
        if (stop.stop_requested()) break;
        if (hasSonyReading(endpoint)) continue;
        if (endpoint.percent == unknownPercent) {
            const auto match = std::ranges::find_if(bluetoothNodes, [&](const Node& node) {
                return (endpoint.container != GUID{} && node.container == endpoint.container) ||
                       node.id.find(endpoint.address) != std::wstring::npos;
            });
            if (match != bluetoothNodes.end()) endpoint.percent = match->percent;
        }
        if (endpoint.percent == unknownPercent && endpoint.bleInstance) {
            endpoint.percent = gattBattery(endpoint.bleInstance, stop);
        }
        if (endpoint.percent != unknownPercent) {
            result.push_back({std::move(endpoint.name), endpoint.percent, false, endpoint.kind, std::move(endpoint.address)});
        }
    }
    for (auto& gamepad : gamepads) result.push_back(std::move(gamepad.battery));
    appendVendorBatteries(result, stop);
    return result;
}

} // namespace

struct WirelessBatteries::State {
    mutable std::mutex mutex;
    std::condition_variable_any wake;
    bool refresh{};
    std::shared_ptr<const std::vector<WirelessBattery>> devices = std::make_shared<std::vector<WirelessBattery>>();
    std::jthread worker{[this](std::stop_token stop) { scan(stop); }};

    void scan(std::stop_token stop) {
        const WinrtApartment apartment;
        if (!apartment) return;
        BloodyOsd bloody;
        BloodyReceiver receiver;
        std::optional<int> lastMouse;
        std::vector<WirelessBattery> observed;
        auto nextScan = std::chrono::steady_clock::time_point::min();
        bool force = true;
        while (!stop.stop_requested()) {
            auto mouse = receiver.poll();
            if (!mouse) mouse = bloody.poll();
            const bool scanned = force || std::chrono::steady_clock::now() >= nextScan;
            if (scanned) {
                observed = readBatteries(stop);
                nextScan = std::chrono::steady_clock::now() + 25s;
            }
            std::unique_lock lock(mutex);
            if (!stop.stop_requested() && (scanned || mouse != lastMouse)) {
                auto next = observed;
                if (mouse && std::ranges::none_of(next, [](const WirelessBattery& battery) { return battery.name == L"Bloody Mouse"; })) {
                    next.push_back({L"Bloody Mouse", *mouse, true, WirelessDeviceKind::Mouse});
                }
                std::ranges::sort(next, [](const WirelessBattery& a, const WirelessBattery& b) {
                    if (a.name != b.name) return a.name < b.name;
                    if (a.id != b.id) return a.id < b.id;
                    return a.percent < b.percent;
                });
                if (next != *devices) devices = std::make_shared<std::vector<WirelessBattery>>(std::move(next));
                lastMouse = mouse;
            }
            wake.wait_for(lock, stop, 350ms, [&] { return refresh; });
            force = std::exchange(refresh, false);
        }
    }
};

WirelessBatteries::WirelessBatteries() : state_(std::make_unique<State>()) {}
WirelessBatteries::~WirelessBatteries() = default;

std::shared_ptr<const std::vector<WirelessBattery>> WirelessBatteries::snapshot() const {
    const std::lock_guard lock(state_->mutex);
    return state_->devices;
}

void WirelessBatteries::refresh() {
    const std::lock_guard lock(state_->mutex);
    state_->refresh = true;
    state_->wake.notify_one();
}
