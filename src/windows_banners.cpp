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

struct CloseKey {
    void operator()(HKEY key) const { RegCloseKey(key); }
};

using Key = std::unique_ptr<std::remove_pointer_t<HKEY>, CloseKey>;

Key openKey(HKEY parent, const wchar_t* name, REGSAM access) {
    HKEY key{};
    if (RegOpenKeyExW(parent, name, 0, access, &key) != ERROR_SUCCESS) return {};
    return Key(key);
}

std::optional<DWORD> flag(HKEY key, const wchar_t* name) {
    DWORD value{}, type{}, size = sizeof(value);
    const auto status = RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(&value), &size);
    if (status == ERROR_FILE_NOT_FOUND) return defaultBanner;
    if (status != ERROR_SUCCESS || type != REG_DWORD || size != sizeof(value)) return {};
    return value;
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
        const auto value = flag(key.get(), bannerValue);
        if (!value || *value == hide || *value > defaultBanner) continue;
        // Persist the original setting before attempting to change it.
        if (setFlag(journal, sender, *value) == ERROR_SUCCESS && setFlag(key.get(), bannerValue, hide) != ERROR_SUCCESS) {
            RegDeleteValueW(journal, sender);
        }
    }
}

void restoreBanners(HKEY senders, HKEY journal) {
    std::vector<std::pair<std::wstring, DWORD>> previous;
    for (DWORD i = 0;; ++i) {
        wchar_t sender[256]{};
        DWORD length = static_cast<DWORD>(std::size(sender)), type{}, value{}, size = sizeof(value);
        const auto status = RegEnumValueW(journal, i, sender, &length, nullptr, &type, reinterpret_cast<BYTE*>(&value), &size);
        if (status != ERROR_SUCCESS && status != ERROR_MORE_DATA) break;
        if (status == ERROR_SUCCESS && type == REG_DWORD && size == sizeof(value) &&
            (value == 1 || value == defaultBanner)) previous.emplace_back(sender, value);
    }
    for (const auto& [sender, value] : previous) {
        if (sender.empty() || sender.find(L'\\') != std::wstring::npos) continue;
        HKEY raw{};
        const auto opened = RegOpenKeyExW(senders, sender.c_str(), 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &raw);
        const Key key(raw);
        if (opened != ERROR_SUCCESS && opened != ERROR_FILE_NOT_FOUND) continue;
        if (key) {
            const auto current = flag(key.get(), bannerValue);
            if (!current) continue;
            if (*current == hide) {
                const auto status = value == defaultBanner ? RegDeleteValueW(key.get(), bannerValue) :
                                    setFlag(key.get(), bannerValue, value);
                if (status != ERROR_SUCCESS && status != ERROR_FILE_NOT_FOUND) continue;
            }
        }
        RegDeleteValueW(journal, sender.c_str());
    }
}

} // namespace

WindowsBanners::~WindowsBanners() {
    if (suppressing_) restore();
}

void WindowsBanners::update(bool suppress) {
    if (!suppress) {
        if (suppressing_) restore();
        return;
    }
    const auto now = GetTickCount64();
    if (suppressing_ && now < nextScan_) return;
    nextScan_ = now + 1500;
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
    const auto journal = openKey(HKEY_CURRENT_USER, recoveryPath, KEY_QUERY_VALUE | KEY_SET_VALUE);
    if (!journal) return;
    if (const auto senders = openKey(HKEY_CURRENT_USER, sendersPath, KEY_ENUMERATE_SUB_KEYS)) {
        restoreBanners(senders.get(), journal.get());
    }
}
