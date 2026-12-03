#include "bloody_osd.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cwchar>
#include <span>

namespace {

// Bloody Workshop 8 MouseLEDEx uses 40 px high backgrounds and a 1 px strip per 5%.
constexpr int osdHeight = 40;
constexpr std::array osdWidths{87, 116, 145};
constexpr ULONGLONG cacheDuration = 10 * 60 * 1000;

struct Color {
    int red;
    int green;
    int blue;
};

std::optional<int> decodeOsd(std::span<const std::uint32_t> pixels, int width, int height) {
    if (width <= 0 || height < 30 || pixels.size() != static_cast<std::size_t>(width) * height) return {};
    const int logicalWidth = *std::ranges::min_element(osdWidths, {}, [&](int span) {
        return std::abs(span * height - width * osdHeight);
    });
    if (std::abs(logicalWidth * height - width * osdHeight) > 3 * height) return {};

    const auto pixel = [&](int x, int y) {
        const auto color = pixels[(2 * y + 1) * height / (2 * osdHeight) * width +
                                  (2 * x + 1) * width / (2 * logicalWidth)];
        return Color{static_cast<int>(color >> 16 & 255), static_cast<int>(color >> 8 & 255),
                     static_cast<int>(color & 255)};
    };
    const auto metal = [](Color color) {
        const auto [low, high] = std::minmax({color.red, color.green, color.blue});
        return low >= 60 && high - low <= 36;
    };
    const auto readCell = [&](int left) -> std::optional<int> {
        constexpr int top = 6;
        if (left + 27 >= logicalWidth || !metal(pixel(left + 12, top + 3)) ||
            !metal(pixel(left + 12, top + 24))) return {};

        int rows = 0;
        bool gap = false;
        for (int y = top + 23; y >= top + 4; --y) {
            int green = 0, red = 0;
            for (int x = left + 9; x <= left + 19; ++x) {
                const auto color = pixel(x, y);
                green += color.green > 60 && 4 * color.green > 5 * color.red + 60 && color.green > color.blue + 20;
                red += color.red >= 200 && color.red > color.green + 75 && color.red > color.blue + 75;
            }
            if (green < 7 && red < 9) {
                gap = true;
            } else if (gap) {
                return {};
            } else {
                ++rows;
            }
        }
        if (!rows) return {};
        return rows * 5;
    };
    // The positions vary between the default and English OSD layout.
    for (const int left : {64, 60, 35, 6}) {
        if (const auto percent = readCell(left)) return percent;
    }
    return {};
}

HANDLE workshopProcess(DWORD pid) {
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid);
    if (!process) return nullptr;
    wchar_t image[MAX_PATH]{};
    DWORD length = MAX_PATH;
    if (QueryFullProcessImageNameW(process, 0, image, &length)) {
        if (isBloodyProgram(std::wstring_view(image, length))) return process;
    }
    CloseHandle(process);
    return nullptr;
}

std::optional<int> readWindow(HWND window) {
    RECT rect{};
    if (!GetWindowRect(window, &rect)) return {};
    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    if (width < 65 || width > 512 || height < 30 || height > 144) return {};

    const HDC screen = GetDC(nullptr);
    if (!screen) return {};
    const HDC dc = CreateCompatibleDC(screen);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* bits{};
    const HBITMAP image = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    std::optional<int> result;
    if (dc && image && bits) {
        const auto previous = SelectObject(dc, image);
        const auto pixels = std::span(static_cast<const std::uint32_t*>(bits), static_cast<std::size_t>(width) * height);
        DWORD_PTR replied{};
        if (SendMessageTimeoutW(window, WM_PRINT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT | PRF_CHILDREN,
                                SMTO_ABORTIFHUNG | SMTO_BLOCK, 50, &replied)) {
            GdiFlush();
            result = decodeOsd(pixels, width, height);
        }
        if (!result && GetAncestor(WindowFromPoint({rect.left + width / 2, rect.top + height / 2}), GA_ROOT) == window &&
            BitBlt(dc, 0, 0, width, height, screen, rect.left, rect.top, SRCCOPY | CAPTUREBLT)) {
            GdiFlush();
            result = decodeOsd(pixels, width, height);
        }
        SelectObject(dc, previous);
    }
    if (image) DeleteObject(image);
    if (dc) DeleteDC(dc);
    ReleaseDC(nullptr, screen);
    return result;
}

} // namespace

bool isBloodyProgram(std::wstring_view image) {
    const auto name = image.substr(image.find_last_of(L"\\/") + 1);
    for (const std::wstring_view candidate : {L"Bloody7.exe", L"BloodyWorkShop8.exe"}) {
        if (name.size() == candidate.size() &&
            CompareStringOrdinal(name.data(), static_cast<int>(name.size()), candidate.data(),
                                 static_cast<int>(candidate.size()), TRUE) == CSTR_EQUAL) return true;
    }
    return false;
}

BloodyOsd::~BloodyOsd() {
    if (process_) CloseHandle(process_);
}

std::optional<int> BloodyOsd::poll() {
    if (process_ && WaitForSingleObject(process_, 0) == WAIT_OBJECT_0) {
        CloseHandle(process_);
        process_ = nullptr;
        pid_ = 0;
        percent_.reset();
    }
    for (HWND window{}; (window = FindWindowExW(nullptr, window, bloodyStatusClass, nullptr));) {
        if (!IsWindowVisible(window) || IsIconic(window)) continue;
        DWORD pid{};
        GetWindowThreadProcessId(window, &pid);
        if (pid != pid_) {
            const auto process = workshopProcess(pid);
            if (!process) continue;
            if (process_) CloseHandle(process_);
            process_ = process;
            pid_ = pid;
            percent_.reset();
        }
        if (!process_) continue;
        if (const auto percent = readWindow(window)) {
            percent_ = percent;
            validUntil_ = GetTickCount64() + cacheDuration;
            break;
        }
    }
    if (GetTickCount64() >= validUntil_) percent_.reset();
    return percent_;
}
