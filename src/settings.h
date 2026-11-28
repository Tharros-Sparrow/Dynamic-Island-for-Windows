#pragma once

#include <windows.h>

#include "localization.h"

inline constexpr wchar_t productName[] = L"Dynamic-Island-for-Windows";
inline constexpr int minimumOpacity = 25;
inline constexpr COLORREF defaultIslandColor = RGB(9, 9, 11);

enum class IslandSize { Small, Medium, Large };
enum class IslandWindowMode { List, Icons };

struct IslandSettings {
    COLORREF color{defaultIslandColor};
    int opacity{96};
    IslandSize size{IslandSize::Medium};
    IslandWindowMode windowMode{IslandWindowMode::List};
    bool autoMinimize{};
    bool showMixer{true};
    bool showCompact{true};
    Language language{Language::Russian};

    bool operator==(const IslandSettings&) const = default;
    float scale() const;
    static IslandSettings load();
    void save() const;
};
