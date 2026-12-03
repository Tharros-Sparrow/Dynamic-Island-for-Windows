#pragma once

#include <windows.h>

#include <optional>
#include <string_view>

inline constexpr wchar_t bloodyStatusClass[] = L"TformMouseStatusDialog";
bool isBloodyProgram(std::wstring_view image);

class BloodyOsd {
public:
    ~BloodyOsd();
    std::optional<int> poll();

private:
    HANDLE process_{};
    DWORD pid_{};
    std::optional<int> percent_;
    ULONGLONG validUntil_{};
};
