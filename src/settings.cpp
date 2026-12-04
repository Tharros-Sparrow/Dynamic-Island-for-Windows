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

COLORREF readOptionalColor(const wchar_t* key, const std::filesystem::path& path) {
    const UINT color = GetPrivateProfileIntW(section, key, -1, path.c_str());
    return color <= 0xffffff ? color : CLR_INVALID;
}

} // namespace

const IslandTheme* IslandSettings::theme() const {
    return themeIndex > 0 && themeIndex <= static_cast<int>(islandThemes.size()) ? &islandThemes[themeIndex - 1] : nullptr;
}

COLORREF IslandSettings::background() const {
    if (const auto* preset = theme()) {
        return themeBackground == CLR_INVALID ? preset->background : themeBackground;
    }
    return color;
}

COLORREF IslandSettings::foreground() const {
    if (const auto* preset = theme()) {
        return themeForeground == CLR_INVALID ? preset->foreground : themeForeground;
    }
    return textColor;
}

void IslandSettings::selectTheme(int index) {
    themeIndex = std::clamp(index, 0, static_cast<int>(islandThemes.size()));
    themeBackground = CLR_INVALID;
    themeForeground = CLR_INVALID;
}

void IslandSettings::setBackground(COLORREF value) {
    if (const auto* preset = theme()) {
        themeBackground = value == preset->background ? CLR_INVALID : value;
    } else {
        color = value;
    }
}

void IslandSettings::setForeground(COLORREF value) {
    if (const auto* preset = theme()) {
        themeForeground = value == preset->foreground ? CLR_INVALID : value;
    } else {
        textColor = value;
    }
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
        constexpr std::array legacyScales{85, 100, 120};
        const auto legacySize = std::clamp<int>(GetPrivateProfileIntW(section, L"Size", 1, path.c_str()),
                                               0, static_cast<int>(legacyScales.size()) - 1);
        result.scalePercent = std::clamp<int>(GetPrivateProfileIntW(section, L"ScalePercent", legacyScales[legacySize], path.c_str()),
                                               minimumScale, maximumScale);
        result.textColor = readOptionalColor(L"TextColor", path);
        wchar_t themeId[64]{};
        const auto length = GetPrivateProfileStringW(section, L"Theme", L"", themeId, std::size(themeId), path.c_str());
        const auto theme = std::ranges::find(islandThemes, std::wstring_view(themeId, length), &IslandTheme::id);
        if (theme != islandThemes.end()) {
            result.themeIndex = static_cast<int>(theme - islandThemes.begin()) + 1;
            result.themeBackground = readOptionalColor(L"ThemeBackground", path);
            result.themeForeground = readOptionalColor(L"ThemeForeground", path);
        }
        result.fontIndex = std::clamp<int>(GetPrivateProfileIntW(section, L"Font", 0, path.c_str()),
                                            0, static_cast<int>(islandFonts.size()) - 1);
        const auto edge = GetPrivateProfileIntW(section, L"Edge", 0, path.c_str());
        if (edge < islandEdgeCount) result.edge = static_cast<IslandEdge>(edge);
        const auto alignment = GetPrivateProfileIntW(section, L"Alignment", 1, path.c_str());
        const int alignedPosition = (alignment <= 2 ? static_cast<int>(alignment) : 1) * (edgePositionSteps / 2);
        const auto horizontal = GetPrivateProfileIntW(section, L"HorizontalPosition", alignedPosition, path.c_str());
        const int previousPosition = horizontal <= edgePositionSteps ? static_cast<int>(horizontal) : alignedPosition;
        const auto position = GetPrivateProfileIntW(section, L"EdgePosition", previousPosition, path.c_str());
        result.edgePosition = position <= edgePositionSteps ? static_cast<int>(position) : previousPosition;
        result.windowMode = GetPrivateProfileIntW(section, L"IconsOnly", 0, path.c_str()) ? IslandWindowMode::Icons : IslandWindowMode::List;
        result.autoMinimize = GetPrivateProfileIntW(section, L"AutoMinimize", result.autoMinimize, path.c_str()) != 0;
        result.showMixer = GetPrivateProfileIntW(section, L"ShowMixer", 1, path.c_str()) != 0;
        result.showCompact = GetPrivateProfileIntW(section, L"ShowCompact", result.showCompact, path.c_str()) != 0;
        result.showNotifications = GetPrivateProfileIntW(section, L"ShowNotifications", 0, path.c_str()) != 0;
        result.hideWindowsBanners = GetPrivateProfileIntW(section, L"HideWindowsBanners", 1, path.c_str()) != 0;
        result.quietNotifications = GetPrivateProfileIntW(section, L"QuietNotifications", 0, path.c_str()) != 0;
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
        const auto* preset = theme();
        WritePrivateProfileStringW(section, L"Theme", preset ? preset->id.data() : L"", path.c_str());
        WritePrivateProfileStringW(section, L"ThemeBackground", std::to_wstring(static_cast<int>(themeBackground)).c_str(), path.c_str());
        WritePrivateProfileStringW(section, L"ThemeForeground", std::to_wstring(static_cast<int>(themeForeground)).c_str(), path.c_str());
        WritePrivateProfileStringW(section, L"Font", std::to_wstring(fontIndex).c_str(), path.c_str());
        WritePrivateProfileStringW(section, L"Edge", std::to_wstring(static_cast<int>(edge)).c_str(), path.c_str());
        WritePrivateProfileStringW(section, L"EdgePosition", std::to_wstring(edgePosition).c_str(), path.c_str());
        WritePrivateProfileStringW(section, L"IconsOnly", windowMode == IslandWindowMode::Icons ? L"1" : L"0", path.c_str());
        WritePrivateProfileStringW(section, L"AutoMinimize", autoMinimize ? L"1" : L"0", path.c_str());
        WritePrivateProfileStringW(section, L"ShowMixer", showMixer ? L"1" : L"0", path.c_str());
        WritePrivateProfileStringW(section, L"ShowCompact", showCompact ? L"1" : L"0", path.c_str());
        WritePrivateProfileStringW(section, L"ShowNotifications", showNotifications ? L"1" : L"0", path.c_str());
        WritePrivateProfileStringW(section, L"HideWindowsBanners", hideWindowsBanners ? L"1" : L"0", path.c_str());
        WritePrivateProfileStringW(section, L"QuietNotifications", quietNotifications ? L"1" : L"0", path.c_str());
        WritePrivateProfileStringW(section, L"Language", language == Language::English ? L"1" : L"0", path.c_str());
    }
}
