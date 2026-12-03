#pragma once

#include <windows.h>

#include <array>
#include <optional>
#include <string>

class BloodyReceiver {
public:
    BloodyReceiver() = default;
    BloodyReceiver(const BloodyReceiver&) = delete;
    BloodyReceiver& operator=(const BloodyReceiver&) = delete;
    ~BloodyReceiver();

    std::optional<int> poll();

private:
    bool open();
    void close();
    void observe(DWORD length, ULONGLONG now);
    void requestTelemetry(bool restart);

    HANDLE device_{INVALID_HANDLE_VALUE};
    std::wstring path_;
    HANDLE ready_{};
    OVERLAPPED operation_{};
    std::array<BYTE, 16> report_{};
    bool pending_{};
    int reference_{};
    std::optional<int> percent_;
    ULONGLONG validUntil_{};
    ULONGLONG reconnectAt_{};
    ULONGLONG requestAt_{};
};
