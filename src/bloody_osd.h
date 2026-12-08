#pragma once

#include "windows_resources.h"

#include <optional>
#include <string_view>

inline constexpr wchar_t bloodyStatusClass[] = L"TformMouseStatusDialog";
bool isBloodyProgram(std::wstring_view image);

class BloodyOsd {
public:
    std::optional<int> poll();

private:
    WinHandle process_;
    DWORD pid_{};
    std::optional<int> percent_;
    ULONGLONG validUntil_{};
};
