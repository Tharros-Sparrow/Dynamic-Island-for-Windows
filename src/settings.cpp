#include "settings.h"

#include <algorithm>
#include <filesystem>
#include <string>

namespace {

constexpr wchar_t section[] = L"Island";
constexpr COLORREF previousDefaultColor = RGB(20, 29, 41);

std::filesystem::path settingsPath() {
    const DWORD size = GetEnvironmentVariableW(L"LOCALAPPDATA", nullptr, 0);
    if (!size) {
        return {};
    }
    std::wstring path(size, L'\0');
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", path.data(), size);
    if (!length || length >= size) {
        return {};
    }
    path.resize(length);
    return std::filesystem::path(path) / productName / L"settings.ini";
}

} // namespace

POINT IslandSettings::position(const RECT& area, SIZE size) const {
    const LONG spareWidth = std::max(0L, area.right - area.left - size.cx);
    const LONG spareHeight = std::max(0L, area.bottom - area.top - size.cy);
    const LONG x = alignment == IslandAlignment::Left ? 0 :
                   alignment == IslandAlignment::Right ? spareWidth : spareWidth / 2;
    return {area.left + x, area.top + (edge == IslandEdge::Bottom ? spareHeight : 0)};
}

IslandSettings IslandSettings::load() {
    IslandSettings result;
    const auto path = settingsPath();
    if (!path.empty()) {
        result.color = GetPrivateProfileIntW(section, L"Color", result.color, path.c_str()) & 0xffffff;
        if (result.color == previousDefaultColor && GetPrivateProfileIntW(section, L"ColorVersion", 0, path.c_str()) == 0) {
            result.color = defaultIslandColor;
        }
        result.opacity = std::clamp<int>(GetPrivateProfileIntW(section, L"Opacity", result.opacity, path.c_str()),
                                         minimumOpacity, 100);
        const auto legacySize = std::clamp<int>(GetPrivateProfileIntW(section, L"Size", 1, path.c_str()),
                                               0, static_cast<int>(islandScalePresets.size()) - 1);
        result.scalePercent = std::clamp<int>(GetPrivateProfileIntW(section, L"ScalePercent", islandScalePresets[legacySize], path.c_str()),
                                               minimumScale, maximumScale);
        const auto textColor = GetPrivateProfileIntW(section, L"TextColor", -1, path.c_str());
        result.textColor = textColor <= 0xffffff ? textColor : CLR_INVALID;
        result.fontIndex = std::clamp<int>(GetPrivateProfileIntW(section, L"Font", 0, path.c_str()),
                                            0, static_cast<int>(islandFonts.size()) - 1);
        result.edge = GetPrivateProfileIntW(section, L"Edge", 0, path.c_str()) == 1 ? IslandEdge::Bottom : IslandEdge::Top;
        const auto alignment = GetPrivateProfileIntW(section, L"Alignment", 1, path.c_str());
        if (alignment <= static_cast<UINT>(IslandAlignment::Right)) {
            result.alignment = static_cast<IslandAlignment>(alignment);
        }
        result.windowMode = GetPrivateProfileIntW(section, L"IconsOnly", 0, path.c_str()) ? IslandWindowMode::Icons : IslandWindowMode::List;
        result.autoMinimize = GetPrivateProfileIntW(section, L"AutoMinimize", result.autoMinimize, path.c_str()) != 0;
        result.showMixer = GetPrivateProfileIntW(section, L"ShowMixer", 1, path.c_str()) != 0;
        result.showCompact = GetPrivateProfileIntW(section, L"ShowCompact", result.showCompact, path.c_str()) != 0;
        result.language = GetPrivateProfileIntW(section, L"Language", 0, path.c_str()) == 1 ? Language::English : Language::Russian;
    }
    return result;
}

void IslandSettings::save() const {
    const auto path = settingsPath();
    if (path.empty()) {
        return;
    }
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (!error) {
        WritePrivateProfileStringW(section, L"ColorVersion", L"1", path.c_str());
        WritePrivateProfileStringW(section, L"Color", std::to_wstring(color).c_str(), path.c_str());
        WritePrivateProfileStringW(section, L"Opacity", std::to_wstring(opacity).c_str(), path.c_str());
        WritePrivateProfileStringW(section, L"ScalePercent", std::to_wstring(scalePercent).c_str(), path.c_str());
        WritePrivateProfileStringW(section, L"TextColor", std::to_wstring(static_cast<int>(textColor)).c_str(), path.c_str());
        WritePrivateProfileStringW(section, L"Font", std::to_wstring(fontIndex).c_str(), path.c_str());
        WritePrivateProfileStringW(section, L"Edge", std::to_wstring(static_cast<int>(edge)).c_str(), path.c_str());
        WritePrivateProfileStringW(section, L"Alignment", std::to_wstring(static_cast<int>(alignment)).c_str(), path.c_str());
        WritePrivateProfileStringW(section, L"IconsOnly", windowMode == IslandWindowMode::Icons ? L"1" : L"0", path.c_str());
        WritePrivateProfileStringW(section, L"AutoMinimize", autoMinimize ? L"1" : L"0", path.c_str());
        WritePrivateProfileStringW(section, L"ShowMixer", showMixer ? L"1" : L"0", path.c_str());
        WritePrivateProfileStringW(section, L"ShowCompact", showCompact ? L"1" : L"0", path.c_str());
        WritePrivateProfileStringW(section, L"Language", language == Language::English ? L"1" : L"0", path.c_str());
    }
}
