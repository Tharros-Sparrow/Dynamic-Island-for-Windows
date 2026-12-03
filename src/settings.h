#pragma once

#include <windows.h>

#include <array>

#include "localization.h"
#include "themes.h"

inline constexpr wchar_t productName[] = L"Dynamic-Island-for-Windows";
inline constexpr int minimumOpacity = 25;
inline constexpr int minimumScale = 65;
inline constexpr int maximumScale = 150;
inline constexpr COLORREF defaultIslandColor = RGB(9, 9, 11);
inline constexpr std::array islandScalePresets{85, 100, 120};
inline constexpr std::array islandFonts{L"Segoe UI", L"Arial", L"Tahoma", L"Verdana", L"Georgia", L"Consolas"};

enum class IslandEdge { Top, Bottom };
enum class IslandAlignment { Left, Center, Right };
enum class IslandWindowMode { List, Icons };

struct IslandSettings {
    COLORREF color{defaultIslandColor};
    COLORREF textColor{CLR_INVALID};
    int opacity{96};
    int scalePercent{100};
    int fontIndex{};
    IslandEdge edge{IslandEdge::Top};
    IslandAlignment alignment{IslandAlignment::Center};
    IslandWindowMode windowMode{IslandWindowMode::List};
    bool autoMinimize{};
    bool showMixer{true};
    bool showCompact{true};
    bool showNotifications{};
    bool hideWindowsBanners{true};
    bool quietNotifications{};
    Language language{Language::Russian};
    int themeIndex{};
    COLORREF themeBackground{CLR_INVALID};
    COLORREF themeForeground{CLR_INVALID};

    bool operator==(const IslandSettings&) const = default;
    float scale() const { return scalePercent / 100.0f; }
    POINT position(const RECT& area, SIZE size) const;
    const IslandTheme* theme() const;
    COLORREF background() const;
    COLORREF foreground() const;
    void selectTheme(int index);
    void setBackground(COLORREF value);
    void setForeground(COLORREF value);
    static IslandSettings load();
    void save() const;
};
