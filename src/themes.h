#pragma once

#include <windows.h>

#include <array>
#include <optional>
#include <string_view>

struct IslandTheme {
    std::wstring_view id;
    const wchar_t* name;
    COLORREF background;
    COLORREF foreground;
    COLORREF accent;
    std::optional<std::array<COLORREF, 9>> extraColors;
};

constexpr COLORREF themeColor(unsigned hex) {
    return RGB(hex >> 16, hex >> 8, hex);
}

inline constexpr auto islandThemes = std::to_array<IslandTheme>({
    {L"gruvbox-dark-soft", L"Gruvbox Dark Soft", themeColor(0x32302F), themeColor(0xFBF1C7), themeColor(0xD65D0E),
     std::array{themeColor(0xFB4934), themeColor(0xFE8019), themeColor(0xFABD2F), themeColor(0xB8BB26), themeColor(0x8EC07C),
                themeColor(0x83A598), themeColor(0xD3859B), themeColor(0xB3659B), themeColor(0xEEEEEE)}},
    {L"gruvbox-dark-medium", L"Gruvbox Dark Medium", themeColor(0x282828), themeColor(0xFBF1C7), themeColor(0xD65D0E),
     std::array{themeColor(0xCC241D), themeColor(0xD64D0E), themeColor(0xD79921), themeColor(0x98971A), themeColor(0x689D6A),
                themeColor(0x458588), themeColor(0xC16286), themeColor(0xA14286), themeColor(0xEEEEEE)}},
    {L"gruvbox-dark-hard", L"Gruvbox Dark Hard", themeColor(0x1C2021), themeColor(0xFBF1C7), themeColor(0xD65D0E),
     std::array{themeColor(0x9D0006), themeColor(0xAF3A03), themeColor(0xB57614), themeColor(0x79740E), themeColor(0x427B58),
                themeColor(0x076678), themeColor(0x8F3F71), themeColor(0x6F1F71), themeColor(0xEEEEEE)}},
    {L"solarized-dark", L"Solarized Dark", themeColor(0x03303C), themeColor(0xBCC5C5), themeColor(0x859900),
     std::array{themeColor(0xDC322F), themeColor(0xCB4B16), themeColor(0xB58900), themeColor(0x859900), themeColor(0x2AA198),
                themeColor(0x268BD2), themeColor(0xD33682), themeColor(0x6C71C4), themeColor(0xEEEEEE)}},
    {L"dracula", L"Dracula", themeColor(0x282A36), themeColor(0xF8F8F2), themeColor(0xBD93F9),
     std::array{themeColor(0xFF5555), themeColor(0xFFB86C), themeColor(0xF1FA8C), themeColor(0x50FA7B), themeColor(0x59F7D2),
                themeColor(0x8BE9FD), themeColor(0xFF79C6), themeColor(0xBD93F9), themeColor(0xFFFFFF)}},
    {L"nord-dark", L"Nord Dark", themeColor(0x2E3440), themeColor(0xECEFF4), themeColor(0x5E81AC),
     std::array{themeColor(0xBD616A), themeColor(0xD08770), themeColor(0xEBCB8B), themeColor(0xA3BE8C), themeColor(0x8FBCBB),
                themeColor(0x88C0D0), themeColor(0xB48EAD), themeColor(0x81A1C1), themeColor(0xCCCCCC)}},
    {L"arc-dark", L"Arc Dark", themeColor(0x343944), themeColor(0xC1C8D1), themeColor(0x5294E2),
     std::array{themeColor(0xD25252), themeColor(0xEFC090), themeColor(0xFFC600), themeColor(0x7FB347), themeColor(0xBED6FF),
                themeColor(0x79ABFF), themeColor(0xBFA4A4), themeColor(0xD197D9), themeColor(0xCCCCCC)}},
    {L"moonlight", L"Moonlight", themeColor(0x1E2030), themeColor(0xC8D3F5), themeColor(0x82AAFF),
     std::array{themeColor(0xFF5370), themeColor(0xFF995E), themeColor(0xFFC777), themeColor(0xC3E88D), themeColor(0x86E1FC),
                themeColor(0x82AAFF), themeColor(0xFCA7EA), themeColor(0xC597F9), themeColor(0xFFFFFF)}},
    {L"monokai", L"Monokai", themeColor(0x272822), themeColor(0xE8E8E3), themeColor(0xFD9720),
     std::array{themeColor(0xE73C50), themeColor(0xFD9720), themeColor(0xE6DB74), themeColor(0xA6E22D), themeColor(0x66D9EF),
                themeColor(0x7AA6DA), themeColor(0xF92772), themeColor(0xAE81FF), themeColor(0xEEEEEE)}},
    {L"horizon", L"Horizon", themeColor(0x1C1E26), themeColor(0xD5C1AC), themeColor(0xE95378),
     std::array{themeColor(0xE95678), themeColor(0xF09383), themeColor(0xFAB795), themeColor(0x09F7A0), themeColor(0x59E3E3),
                themeColor(0x21BFC2), themeColor(0xDB77CC), themeColor(0xB877DB), themeColor(0xFFFFFF)}},
    {L"doom-one", L"Doom One", themeColor(0x21242B), themeColor(0xBBC2CF), themeColor(0x51AFEF),
     std::array{themeColor(0xFF6C6B), themeColor(0xDA8548), themeColor(0xECBE7B), themeColor(0x98BE65), themeColor(0x46D9FF),
                themeColor(0x51AFEF), themeColor(0xC678DD), themeColor(0xA9A1E1), themeColor(0xCCCCCC)}},
    {L"lantern", L"Lantern", themeColor(0x261B17), themeColor(0xFFFFFF), themeColor(0xE35B15),
     std::array{themeColor(0xE01D1D), themeColor(0xE35B15), themeColor(0xFABC2C), themeColor(0x4D772D), themeColor(0x66A4A4),
                themeColor(0x4395A3), themeColor(0xFAB2C2), themeColor(0xB666E6), themeColor(0xFFFFFF)}},
    {L"deep-dark", L"Deep Dark", themeColor(0x111111), themeColor(0xEFF0F1), themeColor(0x00ADEE),
     std::array{themeColor(0xDA4453), themeColor(0xF79A63), themeColor(0xFDBC4B), themeColor(0x27AE60), themeColor(0x1ABC9C),
                themeColor(0x2980B9), themeColor(0xFE9EAD), themeColor(0x60459F), themeColor(0xFFFFFF)}},
    {L"brave-dark", L"Brave Dark", themeColor(0x222222), themeColor(0xD6D6D6), themeColor(0xF96234), std::nullopt},
    {L"twilight", L"Twilight", themeColor(0x171717), themeColor(0xF7F7F7), themeColor(0x8F9D6A), std::nullopt},
    {L"ubuntu", L"Ubuntu", themeColor(0x2C071A), themeColor(0xF2F1EF), themeColor(0xEF7847), std::nullopt},
    {L"monokai-pro", L"Monokai Pro", themeColor(0x2D2A2E), themeColor(0xECECEA), themeColor(0xFFD866), std::nullopt},
    {L"allure-contrast", L"Allure Contrast", themeColor(0x17191C), themeColor(0xDDDDDD), themeColor(0x5DA892), std::nullopt},
});
