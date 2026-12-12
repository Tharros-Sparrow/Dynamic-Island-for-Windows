#include "settings.h"

#include <algorithm>
#include <filesystem>
#include <string>

namespace {

constexpr wchar_t section[] = L"Island";
constexpr wchar_t monitorsSection[] = L"Monitors";
constexpr UINT maxSavedMonitors = 256;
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
        result.quietNotifications = GetPrivateProfileIntW(section, L"QuietNotifications", 0, path.c_str()) != 0;
        result.language = GetPrivateProfileIntW(section, L"Language", 0, path.c_str()) == 1 ? Language::English : Language::Russian;
    }
    return result;
}

bool IslandSettings::save() const {
    const auto path = settingsPath();
    if (path.empty()) return false;

    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) return false;

    bool saved = true;
    const auto write = [&](const wchar_t* key, const wchar_t* value) {
        if (!WritePrivateProfileStringW(section, key, value, path.c_str())) saved = false;
    };
    const auto writeNumber = [&](const wchar_t* key, auto value) {
        write(key, std::to_wstring(value).c_str());
    };
    write(L"ColorVersion", L"1");
    writeNumber(L"Color", color);
    writeNumber(L"Opacity", opacity);
    writeNumber(L"ScalePercent", scalePercent);
    writeNumber(L"TextColor", static_cast<int>(textColor));
    const auto* preset = theme();
    write(L"Theme", preset ? preset->id.data() : L"");
    writeNumber(L"ThemeBackground", static_cast<int>(themeBackground));
    writeNumber(L"ThemeForeground", static_cast<int>(themeForeground));
    writeNumber(L"Font", fontIndex);
    writeNumber(L"Edge", static_cast<int>(edge));
    writeNumber(L"EdgePosition", edgePosition);
    writeNumber(L"IconsOnly", windowMode == IslandWindowMode::Icons);
    writeNumber(L"AutoMinimize", autoMinimize);
    writeNumber(L"ShowMixer", showMixer);
    writeNumber(L"ShowCompact", showCompact);
    writeNumber(L"ShowNotifications", showNotifications);
    writeNumber(L"QuietNotifications", quietNotifications);
    writeNumber(L"Language", language == Language::English);
    return saved;
}

IslandSettings MonitorSettings::forMonitor(const IslandSettings& defaults, std::wstring_view id) const {
    auto result = defaults;
    result.showAllMonitors = singleMonitor.empty();
    if (const auto found = placements.find(id); found != placements.end()) {
        result.edge = found->second.edge;
        result.edgePosition = found->second.position;
    }
    return result;
}

MonitorSettings MonitorSettings::load() {
    MonitorSettings result;
    const auto path = settingsPath();
    if (path.empty()) return result;
    wchar_t id[256]{};
    GetPrivateProfileStringW(monitorsSection, L"SingleMonitor", L"", id, std::size(id), path.c_str());
    result.singleMonitor = id;
    const UINT count = std::min(maxSavedMonitors, GetPrivateProfileIntW(monitorsSection, L"Count", 0, path.c_str()));
    for (UINT index = 0; index < count; ++index) {
        const auto name = L"Monitor." + std::to_wstring(index);
        GetPrivateProfileStringW(name.c_str(), L"Id", L"", id, std::size(id), path.c_str());
        const auto edge = GetPrivateProfileIntW(name.c_str(), L"Edge", -1, path.c_str());
        const auto position = GetPrivateProfileIntW(name.c_str(), L"Position", -1, path.c_str());
        if (*id && edge < islandEdgeCount && position <= edgePositionSteps) {
            result.placements.emplace(id, IslandPlacement{static_cast<IslandEdge>(edge), static_cast<int>(position)});
        }
    }
    return result;
}

bool MonitorSettings::save() const {
    const auto path = settingsPath();
    if (path.empty()) return false;
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) return false;

    UINT index = 0;
    for (const auto& [id, placement] : placements) {
        if (index == maxSavedMonitors) break;
        const auto name = L"Monitor." + std::to_wstring(index++);
        if (!WritePrivateProfileStringW(name.c_str(), L"Id", id.c_str(), path.c_str()) ||
            !WritePrivateProfileStringW(name.c_str(), L"Edge", std::to_wstring(static_cast<int>(placement.edge)).c_str(), path.c_str()) ||
            !WritePrivateProfileStringW(name.c_str(), L"Position", std::to_wstring(placement.position).c_str(), path.c_str())) return false;
    }
    return WritePrivateProfileStringW(monitorsSection, L"Count", std::to_wstring(index).c_str(), path.c_str()) &&
           WritePrivateProfileStringW(monitorsSection, L"SingleMonitor", singleMonitor.c_str(), path.c_str());
}
