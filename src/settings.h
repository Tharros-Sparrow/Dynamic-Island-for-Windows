#pragma once

#include <windows.h>

#include <array>
#include <map>
#include <string>
#include <string_view>

#include "localization.h"
#include "themes.h"

inline constexpr wchar_t productName[] = L"Dynamic-Island-for-Windows";
inline constexpr int minimumOpacity = 25;
inline constexpr int minimumScale = 65;
inline constexpr int maximumScale = 150;
inline constexpr int edgePositionSteps = 1000;
inline constexpr COLORREF defaultIslandColor = RGB(9, 9, 11);
inline constexpr std::array islandFonts{L"Segoe UI", L"Arial", L"Tahoma", L"Verdana", L"Georgia", L"Consolas"};

enum class IslandEdge { Top, Bottom, Left, Right };
inline constexpr int islandEdgeCount = 4;
inline constexpr bool isSideEdge(IslandEdge edge) { return edge == IslandEdge::Left || edge == IslandEdge::Right; }
enum class IslandWindowMode { List, Icons };

struct IslandSettings {
    COLORREF color{defaultIslandColor};
    COLORREF textColor{CLR_INVALID};
    int opacity{96};
    int scalePercent{100};
    int fontIndex{};
    IslandEdge edge{IslandEdge::Top};
    int edgePosition{edgePositionSteps / 2};
    IslandWindowMode windowMode{IslandWindowMode::List};
    bool autoMinimize{};
    bool showMixer{true};
    bool showCompact{true};
    bool showAllMonitors{true};
    bool showNotifications{};
    bool quietNotifications{};
    Language language{Language::Russian};
    int themeIndex{};
    COLORREF themeBackground{CLR_INVALID};
    COLORREF themeForeground{CLR_INVALID};

    bool operator==(const IslandSettings&) const = default;
    float scale() const { return scalePercent / 100.0f; }
    float alongEdge() const { return static_cast<float>(edgePosition) / edgePositionSteps; }
    float horizontalAnchor() const { return isSideEdge(edge) ? (edge == IslandEdge::Right ? 1.0f : 0.0f) : alongEdge(); }
    float verticalAnchor() const { return isSideEdge(edge) ? alongEdge() : (edge == IslandEdge::Bottom ? 1.0f : 0.0f); }
    const IslandTheme* theme() const;
    COLORREF background() const;
    COLORREF foreground() const;
    void selectTheme(int index);
    void setBackground(COLORREF value);
    void setForeground(COLORREF value);
    static IslandSettings load();
    bool save() const;
};

struct IslandPlacement {
    IslandEdge edge;
    int position;
    bool operator==(const IslandPlacement&) const = default;
};

struct MonitorSettings {
    std::wstring singleMonitor;
    std::map<std::wstring, IslandPlacement, std::less<>> placements;

    IslandSettings forMonitor(const IslandSettings& defaults, std::wstring_view id) const;
    static MonitorSettings load();
    bool save() const;
};
