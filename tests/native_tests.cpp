#include "settings.h"
#include "windows_banners.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>

namespace {

bool check(bool condition, const char* message) {
    if (!condition) std::cerr << message << '\n';
    return condition;
}

bool settingsTest() {
    const auto folder = std::filesystem::current_path() /
                        (L"test-settings-" + std::to_wstring(GetCurrentProcessId()));
    if (!check(std::filesystem::create_directory(folder), "Could not create the settings test directory.")) return false;
    const auto dataFolder = folder / productName;
    struct Cleanup {
        std::filesystem::path folder;
        std::filesystem::path dataFolder;
        ~Cleanup() {
            std::error_code error;
            std::filesystem::remove(dataFolder / L"settings.ini", error);
            std::filesystem::remove(dataFolder, error);
            std::filesystem::remove(folder, error);
        }
    } cleanup{folder, dataFolder};
    if (!check(SetEnvironmentVariableW(L"LOCALAPPDATA", folder.c_str()) != FALSE, "Could not isolate settings.")) return false;

    IslandSettings settings;
    settings.opacity = 71;
    settings.language = Language::English;
    settings.selectTheme(1);
    settings.setBackground(RGB(17, 18, 19));
    {
        const std::ofstream blocked(dataFolder);
        if (!check(static_cast<bool>(blocked), "Could not block the settings path.")) return false;
    }
    if (!check(!settings.save(), "Settings save must report a blocked directory.")) return false;
    std::filesystem::remove(dataFolder);
    if (!check(settings.save(), "Settings retry must succeed.")) return false;
    return check(IslandSettings::load() == settings, "Saved settings must round-trip.");
}

struct CloseKey {
    void operator()(HKEY key) const { RegCloseKey(key); }
};
using Key = std::unique_ptr<std::remove_pointer_t<HKEY>, CloseKey>;

Key createKey(HKEY parent, const wchar_t* name) {
    HKEY key{};
    const auto status = RegCreateKeyExW(parent, name, 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_ALL_ACCESS, nullptr, &key, nullptr);
    if (status != ERROR_SUCCESS) {
        std::wcerr << L"Could not create test key " << name << L": " << status << L'\n';
        return {};
    }
    return Key(key);
}

bool setBanner(HKEY key, DWORD value) {
    return RegSetValueExW(key, L"ShowBanner", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value)) == ERROR_SUCCESS;
}

bool bannerEquals(HKEY key, std::optional<DWORD> expected) {
    DWORD value{}, size = sizeof(value);
    const auto status = RegGetValueW(key, nullptr, L"ShowBanner", RRF_RT_REG_DWORD, nullptr, &value, &size);
    return expected ? status == ERROR_SUCCESS && value == *expected : status == ERROR_FILE_NOT_FOUND;
}

bool bannersTest() {
    const auto name = L"Software\\Dynamic-Island-test-" + std::to_wstring(GetCurrentProcessId()) +
                      L"-" + std::to_wstring(GetTickCount64());
    const auto root = createKey(HKEY_CURRENT_USER, name.c_str());
    if (!root) return false;
    struct Cleanup {
        const std::wstring& name;
        ~Cleanup() {
            RegOverridePredefKey(HKEY_CURRENT_USER, nullptr);
            RegDeleteTreeW(HKEY_CURRENT_USER, name.c_str());
        }
    } cleanup{name};
    if (!check(RegOverridePredefKey(HKEY_CURRENT_USER, root.get()) == ERROR_SUCCESS,
               "Could not isolate the test registry.")) return false;

    constexpr wchar_t senderPath[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Notifications\\Settings";
    const auto senders = createKey(root.get(), senderPath);
    if (!senders) return false;
    const auto automatic = createKey(senders.get(), L"Automatic");
    const auto explicitDefault = createKey(senders.get(), L"Explicit");
    const auto enabled = createKey(senders.get(), L"Enabled");
    if (!automatic || !explicitDefault || !enabled ||
        !setBanner(explicitDefault.get(), 2) || !setBanner(enabled.get(), 1)) return false;

    WindowsBanners banners;
    banners.update(true);
    if (!check(bannerEquals(automatic.get(), 0) && bannerEquals(explicitDefault.get(), 0) && bannerEquals(enabled.get(), 0),
               "The test senders must be suppressed.")) return false;

    constexpr wchar_t invalid[] = L"temporary";
    if (RegSetValueExW(enabled.get(), L"ShowBanner", 0, REG_SZ, reinterpret_cast<const BYTE*>(invalid), sizeof(invalid))
        != ERROR_SUCCESS) return false;
    banners.update(false);
    if (!check(bannerEquals(automatic.get(), std::nullopt) && bannerEquals(explicitDefault.get(), 2),
               "Restoration must distinguish absent and explicit defaults.")) return false;
    if (!setBanner(enabled.get(), 0)) return false;
    Sleep(1600);
    banners.update(false);
    return check(bannerEquals(enabled.get(), 1), "A failed restoration must be retried.");
}

} // namespace

int main() {
    if (!settingsTest()) return 1;
    return bannersTest() ? 0 : 1;
}
