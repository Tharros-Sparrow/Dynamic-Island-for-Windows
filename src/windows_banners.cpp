#include "windows_banners.h"

#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace {

constexpr wchar_t sendersPath[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Notifications\\Settings";
constexpr wchar_t recoveryPath[] = L"Software\\Dynamic-Island-for-Windows\\NotificationBanners";
constexpr wchar_t bannerValue[] = L"ShowBanner";
constexpr DWORD defaultBanner = 2;
constexpr DWORD hide = 0;
// Older journals encoded an absent value as 2. Use a separate value for an explicit 2.
constexpr DWORD savedDefault = 3;
constexpr ULONGLONG scanInterval = 1500;

struct BannerSetting {
    DWORD value;
    bool present;
};

struct CloseKey {
    void operator()(HKEY key) const { RegCloseKey(key); }
};

using Key = std::unique_ptr<std::remove_pointer_t<HKEY>, CloseKey>;

Key openKey(HKEY parent, const wchar_t* name, REGSAM access) {
    HKEY key{};
    if (RegOpenKeyExW(parent, name, 0, access, &key) != ERROR_SUCCESS) return {};
    return Key(key);
}

std::optional<BannerSetting> bannerSetting(HKEY key) {
    DWORD value{}, type{}, size = sizeof(value);
    const auto status = RegQueryValueExW(key, bannerValue, nullptr, &type, reinterpret_cast<BYTE*>(&value), &size);
    if (status == ERROR_FILE_NOT_FOUND) return BannerSetting{defaultBanner, false};
    if (status != ERROR_SUCCESS || type != REG_DWORD || size != sizeof(value)) return {};
    return BannerSetting{value, true};
}

LSTATUS setFlag(HKEY key, const wchar_t* name, DWORD value) {
    return RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
}

void suppressBanners(HKEY senders, HKEY journal) {
    for (DWORD i = 0;; ++i) {
        wchar_t sender[256]{};
        DWORD length = static_cast<DWORD>(std::size(sender));
        if (RegEnumKeyExW(senders, i, sender, &length, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
        const auto key = openKey(senders, sender, KEY_QUERY_VALUE | KEY_SET_VALUE);
        if (!key) continue;
        const auto setting = bannerSetting(key.get());
        if (!setting || setting->value == hide || setting->value > defaultBanner) continue;
        const auto original = setting->present && setting->value == defaultBanner ? savedDefault : setting->value;
        // Persist the original setting before attempting to change it.
        if (setFlag(journal, sender, original) == ERROR_SUCCESS && setFlag(key.get(), bannerValue, hide) != ERROR_SUCCESS) {
            RegDeleteValueW(journal, sender);
        }
    }
}

bool restoreBanners(HKEY senders, HKEY journal) {
    bool complete = true;
    std::vector<std::pair<std::wstring, DWORD>> previous;
    for (DWORD i = 0;; ++i) {
        wchar_t sender[256]{};
        DWORD length = static_cast<DWORD>(std::size(sender)), type{}, value{}, size = sizeof(value);
        const auto status = RegEnumValueW(journal, i, sender, &length, nullptr, &type, reinterpret_cast<BYTE*>(&value), &size);
        if (status == ERROR_NO_MORE_ITEMS) break;
        if (status != ERROR_SUCCESS && status != ERROR_MORE_DATA) return false;
        if (status == ERROR_SUCCESS && type == REG_DWORD && size == sizeof(value) &&
            (value == 1 || value == defaultBanner || value == savedDefault)) previous.emplace_back(sender, value);
    }
    for (const auto& [sender, value] : previous) {
        if (sender.empty() || sender.find(L'\\') != std::wstring::npos) continue;
        HKEY raw{};
        const auto opened = RegOpenKeyExW(senders, sender.c_str(), 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &raw);
        const Key key(raw);
        if (opened != ERROR_SUCCESS && opened != ERROR_FILE_NOT_FOUND) {
            complete = false;
            continue;
        }
        if (key) {
            const auto current = bannerSetting(key.get());
            if (!current) {
                complete = false;
                continue;
            }
            if (current->value == hide) {
                const auto status = value == defaultBanner ? RegDeleteValueW(key.get(), bannerValue) :
                                    setFlag(key.get(), bannerValue, value == savedDefault ? defaultBanner : value);
                if (status != ERROR_SUCCESS && status != ERROR_FILE_NOT_FOUND) {
                    complete = false;
                    continue;
                }
            }
        }
        const auto deleted = RegDeleteValueW(journal, sender.c_str());
        if (deleted != ERROR_SUCCESS && deleted != ERROR_FILE_NOT_FOUND) complete = false;
    }
    return complete;
}

} // namespace

WindowsBanners::~WindowsBanners() {
    if (suppressing_ || restorePending_) restore();
}

void WindowsBanners::update(bool suppress) {
    const auto now = GetTickCount64();
    if (!suppress) {
        if (suppressing_ || (restorePending_ && now >= nextScan_)) restore();
        return;
    }
    if (suppressing_ && now < nextScan_) return;
    nextScan_ = now + scanInterval;
    suppressing_ = true;
    const auto senders = openKey(HKEY_CURRENT_USER, sendersPath, KEY_ENUMERATE_SUB_KEYS);
    if (!senders) return;
    HKEY raw{};
    if (RegCreateKeyExW(HKEY_CURRENT_USER, recoveryPath, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &raw, nullptr) != ERROR_SUCCESS) {
        return;
    }
    const Key journal(raw);
    suppressBanners(senders.get(), journal.get());
}

void WindowsBanners::restore() {
    suppressing_ = false;
    nextScan_ = GetTickCount64() + scanInterval;
    HKEY raw{};
    const auto opened = RegOpenKeyExW(HKEY_CURRENT_USER, recoveryPath, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &raw);
    const Key journal(raw);
    restorePending_ = opened != ERROR_FILE_NOT_FOUND;
    if (opened != ERROR_SUCCESS) return;
    if (const auto senders = openKey(HKEY_CURRENT_USER, sendersPath, KEY_ENUMERATE_SUB_KEYS)) {
        restorePending_ = !restoreBanners(senders.get(), journal.get());
    }
}
