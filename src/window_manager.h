#pragma once

#include "windows_resources.h"

#include <windows.h>

#include <string>
#include <unordered_map>
#include <vector>

struct WindowId {
    HWND handle{};
    DWORD process{};
    DWORD thread{};

    bool operator==(const WindowId&) const = default;
    explicit operator bool() const { return thread != 0; }
};

struct WindowEntry {
    WindowId id;
    std::wstring title;
    bool pinned{};

    bool operator==(const WindowEntry&) const = default;
};

WindowId identifyWindow(HWND window);
HWND applicationWindow(HWND window);
bool isApplicationWindow(HWND window);
bool coversMonitor(HWND window, const RECT& monitor);

struct ITaskbarList;

struct MonitorWindows {
    WindowId visibleWindow;
    std::vector<WindowEntry> minimized;
};

using WindowsByMonitor = std::unordered_map<HMONITOR, MonitorWindows>;

class WindowManager {
public:
    WindowManager();
    ~WindowManager();
    void refresh(HWND foreground, WindowsByMonitor& monitors, bool collect, WindowId returning);
    bool requestActivation(const WindowId& window);
    void togglePin(const WindowId& window);
    bool restoreAutomaticallyMinimized();
    void restoreAll();
    void taskbarRecreated();

private:
    struct ManagedWindow {
        WindowId id;
        bool seenMinimized{};
        bool tabRemoved{};
        bool restoring{};
    };

    struct PinOverride {
        WindowId id;
        bool pinned{};
    };

    ITaskbarList* taskbar();
    bool removeTaskbarButton(HWND window);
    void restoreTaskbarButton(HWND window);
    bool isPinned(const WindowId& window) const;

    ComPtr<ITaskbarList> taskbar_;
    ULONGLONG nextTaskbarConnection_{};
    std::unordered_map<HWND, ManagedWindow> managed_;
    std::unordered_map<HWND, PinOverride> pinOverrides_;
};
