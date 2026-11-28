#include "window_manager.h"

#include <dwmapi.h>
#include <shobjidl.h>

#include <algorithm>
#include <string_view>

namespace {

constexpr wchar_t removedTabProperty[] = L"AppHelper.RemovedTaskbarTab";
constexpr wchar_t pinnedProperty[] = L"AppHelper.KeepWindowOpen";
constexpr wchar_t autoMinimizedProperty[] = L"AppHelper.AutomaticallyMinimized";
constexpr UINT_PTR minimizeRequested = 1;
constexpr UINT_PTR minimizeObserved = 2;

std::wstring windowTitle(HWND window) {
    wchar_t title[512]{};
    const int length = GetWindowTextW(window, title, static_cast<int>(std::size(title)));
    return {title, static_cast<std::size_t>(length)};
}

BOOL CALLBACK enumerateWindows(HWND window, LPARAM data) {
    auto& handles = *reinterpret_cast<std::vector<HWND>*>(data);
    handles.push_back(window);
    return TRUE;
}

bool restoreAutomaticWindow(HWND window) {
    const auto state = reinterpret_cast<UINT_PTR>(GetPropW(window, autoMinimizedProperty));
    if (!state) {
        return true;
    }
    // A queued minimize may still be pending on the owning thread.
    if ((state == minimizeRequested || IsIconic(window)) && !ShowWindowAsync(window, SW_SHOWNOACTIVATE)) {
        return false;
    }
    RemovePropW(window, autoMinimizedProperty);
    return true;
}

} // namespace

bool isApplicationWindow(HWND window) {
    if (!window || !IsWindowVisible(window) || window == GetShellWindow() || window == GetDesktopWindow()) {
        return false;
    }

    const auto style = GetWindowLongPtrW(window, GWL_STYLE);
    const auto extended = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if ((style & WS_CHILD) || (extended & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE))) {
        return false;
    }
    if (GetWindow(window, GW_OWNER) && !(extended & WS_EX_APPWINDOW)) {
        return false;
    }

    wchar_t buffer[128]{};
    GetClassNameW(window, buffer, static_cast<int>(std::size(buffer)));
    const std::wstring_view className(buffer);
    if (className == L"Progman" || className == L"WorkerW" || className == L"Shell_TrayWnd" ||
        className == L"Shell_SecondaryTrayWnd" || className == L"MultitaskingViewFrame" ||
        className == L"TaskSwitcherWnd" || className == L"Windows.UI.Core.CoreWindow" ||
        className == L"XamlExplorerHostIslandWindow") {
        return false;
    }

    DWORD cloaked = 0;
    return FAILED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) || cloaked == 0;
}

WindowId identifyWindow(HWND window) {
    WindowId id{window};
    if (window) {
        id.thread = GetWindowThreadProcessId(window, &id.process);
    }
    return id;
}

HWND applicationWindow(HWND window) {
    HWND root = GetAncestor(window, GA_ROOT);
    if (root && !(GetWindowLongPtrW(root, GWL_EXSTYLE) & WS_EX_APPWINDOW)) {
        root = GetAncestor(root, GA_ROOTOWNER);
    }
    return root;
}

bool coversMonitor(HWND window, const RECT& monitor) {
    if (!isApplicationWindow(window) || IsIconic(window) || IsZoomed(window)) {
        return false;
    }
    RECT frame{};
    if (FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &frame, sizeof(frame))) &&
        !GetWindowRect(window, &frame)) {
        return false;
    }
    return frame.left <= monitor.left && frame.top <= monitor.top &&
           frame.right >= monitor.right && frame.bottom >= monitor.bottom;
}

WindowManager::~WindowManager() {
    if (taskbar_) {
        taskbar_->Release();
    }
}

ITaskbarList* WindowManager::taskbar() {
    if (!taskbar_ && GetTickCount64() >= nextTaskbarConnection_) {
        nextTaskbarConnection_ = GetTickCount64() + 2000;
        if (GetShellWindow() && SUCCEEDED(CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER,
                                                           IID_PPV_ARGS(&taskbar_))) && FAILED(taskbar_->HrInit())) {
            taskbar_->Release();
            taskbar_ = nullptr;
        }
    }
    return taskbar_;
}

bool WindowManager::removeTaskbarButton(HWND window) {
    auto* list = taskbar();
    if (!list) {
        return false;
    }
    // The marker follows the HWND, including if AppHelper is restarted unexpectedly.
    const bool alreadyMarked = GetPropW(window, removedTabProperty) != nullptr;
    if (!alreadyMarked && !SetPropW(window, removedTabProperty, reinterpret_cast<HANDLE>(1))) {
        return false;
    }
    if (SUCCEEDED(list->DeleteTab(window))) {
        return true;
    }
    if (!alreadyMarked) {
        RemovePropW(window, removedTabProperty);
    }
    return false;
}

void WindowManager::restoreTaskbarButton(HWND window) {
    if (!GetPropW(window, removedTabProperty)) {
        return;
    }
    if (auto* list = taskbar(); list && SUCCEEDED(list->AddTab(window))) {
        RemovePropW(window, removedTabProperty);
    }
}

void WindowManager::taskbarRecreated() {
    if (taskbar_) {
        taskbar_->Release();
        taskbar_ = nullptr;
    }
    nextTaskbarConnection_ = 0;
    for (auto& [window, state] : managed_) {
        state.tabRemoved = false;
    }
}

bool WindowManager::isPinned(const WindowId& window) const {
    const auto localPin = pinOverrides_.find(window.handle);
    if (localPin != pinOverrides_.end() && localPin->second.id == window) {
        return localPin->second.pinned;
    }
    return GetPropW(window.handle, pinnedProperty) != nullptr;
}

void WindowManager::togglePin(const WindowId& window) {
    const HWND handle = window.handle;
    if (!window || identifyWindow(handle) != window || !isApplicationWindow(handle)) {
        return;
    }
    const bool pinned = !isPinned(window);
    if (pinned && IsIconic(handle) && !ShowWindowAsync(handle, SW_SHOWNOACTIVATE)) {
        return;
    }

    // A window property survives an island restart and ends with the window itself.
    const bool saved = pinned ? SetPropW(handle, pinnedProperty, reinterpret_cast<HANDLE>(1)) != FALSE :
                                !GetPropW(handle, pinnedProperty) || RemovePropW(handle, pinnedProperty);
    if (saved) {
        pinOverrides_.erase(handle);
    } else {
        pinOverrides_.insert_or_assign(handle, PinOverride{window, pinned});
    }
}

void WindowManager::refresh(HWND foreground, WindowsByMonitor& monitors, bool collect, WindowId returning) {
    std::erase_if(pinOverrides_, [](const auto& entry) {
        return identifyWindow(entry.first) != entry.second.id;
    });
    for (auto item = managed_.begin(); item != managed_.end();) {
        auto& state = item->second;
        const HWND window = state.id.handle;
        if (identifyWindow(window) != state.id) {
            item = managed_.erase(item);
        } else if (!IsWindowVisible(window)) {
            RemovePropW(window, removedTabProperty);
            RemovePropW(window, autoMinimizedProperty);
            item = managed_.erase(item);
        } else if (state.restoring) {
            restoreTaskbarButton(window);
            if (restoreAutomaticWindow(window) && !IsIconic(window) && !GetPropW(window, removedTabProperty)) {
                item = managed_.erase(item);
            } else {
                ++item;
            }
        } else if (IsIconic(window)) {
            if (!state.seenMinimized) {
                SetPropW(window, autoMinimizedProperty, reinterpret_cast<HANDLE>(minimizeObserved));
            }
            state.seenMinimized = true;
            ++item;
        } else if (state.seenMinimized) {
            RemovePropW(window, autoMinimizedProperty);
            if (isApplicationWindow(window)) {
                restoreTaskbarButton(window);
            }
            item = managed_.erase(item);
        } else {
            ++item;
        }
    }

    const HWND active = applicationWindow(foreground);
    collect = collect && isApplicationWindow(active) && !IsIconic(active) && !windowTitle(active).empty();

    std::vector<HWND> handles;
    EnumWindows(enumerateWindows, reinterpret_cast<LPARAM>(&handles));

    struct VisibleWindow {
        WindowId id;
        HMONITOR monitor;
        bool pinned;
    };
    std::vector<VisibleWindow> visible;
    std::unordered_map<HMONITOR, WindowId> fallback;
    for (HWND window : handles) {
        const auto monitor = MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST);
        const auto display = monitors.find(monitor);
        if (display == monitors.end() || !isApplicationWindow(window)) {
            continue;
        }

        const WindowId id = identifyWindow(window);
        auto title = windowTitle(window);
        if (!id || title.empty()) {
            continue;
        }
        const bool pinned = isPinned(id);
        if (!IsIconic(window)) {
            // Recover a taskbar entry left by an earlier instance or a failed AddTab.
            if (!managed_.contains(window)) {
                restoreTaskbarButton(window);
            }
            visible.push_back({id, monitor, pinned});
            fallback.try_emplace(monitor, id);
            display->second.open.push_back({id, std::move(title), pinned});
            continue;
        }

        display->second.minimized.push_back({id, std::move(title), pinned});
        // The taskbar follows the current minimized state in both automatic and manual modes.
        if (id != returning) {
            auto& state = managed_.try_emplace(window, ManagedWindow{.id = id, .seenMinimized = true}).first->second;
            if (!state.restoring && !state.tabRemoved && IsIconic(window) && GetForegroundWindow() != window) {
                state.tabRemoved = removeTaskbarButton(window);
            }
        } else {
            restoreTaskbarButton(window);
            if (const auto managed = managed_.find(window); managed != managed_.end()) {
                managed->second.tabRemoved = false;
            }
        }
    }

    for (auto& [monitor, display] : monitors) {
        const auto keep = display.visibleWindow;
        if (!keep || identifyWindow(keep.handle) != keep || !isApplicationWindow(keep.handle) ||
            IsIconic(keep.handle) || MonitorFromWindow(keep.handle, MONITOR_DEFAULTTONEAREST) != monitor) {
            const auto top = fallback.find(monitor);
            display.visibleWindow = top == fallback.end() ? WindowId{} : top->second;
        }

        const auto byTitle = [](const WindowEntry& a, const WindowEntry& b) {
            const int order = CompareStringOrdinal(a.title.c_str(), -1, b.title.c_str(), -1, TRUE);
            if (order == CSTR_EQUAL) {
                return reinterpret_cast<UINT_PTR>(a.id.handle) < reinterpret_cast<UINT_PTR>(b.id.handle);
            }
            return order == CSTR_LESS_THAN;
        };
        std::ranges::stable_sort(display.minimized, byTitle);
        std::ranges::stable_sort(display.open, byTitle);
    }

    if (!collect) {
        return;
    }
    for (const auto& candidate : visible) {
        if (GetForegroundWindow() != foreground) {
            break;
        }
        const auto& id = candidate.id;
        if (!candidate.pinned && id.handle != active && id != monitors.at(candidate.monitor).visibleWindow &&
            id != returning && !managed_.contains(id.handle) && identifyWindow(id.handle) == id &&
            !IsIconic(id.handle) && SetPropW(id.handle, autoMinimizedProperty, reinterpret_cast<HANDLE>(minimizeRequested))) {
            if (ShowWindowAsync(id.handle, SW_SHOWMINNOACTIVE)) {
                managed_.emplace(id.handle, ManagedWindow{.id = id});
            } else {
                RemovePropW(id.handle, autoMinimizedProperty);
            }
        }
    }
}

bool WindowManager::requestActivation(const WindowId& window) {
    if (!window || identifyWindow(window.handle) != window || !isApplicationWindow(window.handle)) {
        return false;
    }
    const bool needsRestore = IsIconic(window.handle);
    if (needsRestore && !ShowWindowAsync(window.handle, SW_RESTORE)) {
        return false;
    }
    restoreTaskbarButton(window.handle);
    const bool activated = applicationWindow(GetForegroundWindow()) == window.handle || SetForegroundWindow(window.handle);
    return needsRestore || activated;
}

bool WindowManager::restoreAutomaticallyMinimized() {
    std::vector<HWND> handles;
    EnumWindows(enumerateWindows, reinterpret_cast<LPARAM>(&handles));

    bool restoring = false;
    for (HWND window : handles) {
        if (!GetPropW(window, autoMinimizedProperty)) {
            continue;
        }
        if (!IsWindowVisible(window)) {
            RemovePropW(window, autoMinimizedProperty);
            continue;
        }
        if (const auto id = identifyWindow(window)) {
            managed_.insert_or_assign(window, ManagedWindow{.id = id, .restoring = true});
            restoring = true;
        }
    }
    return restoring;
}

void WindowManager::restoreAll() {
    for (const auto& [window, state] : managed_) {
        if (identifyWindow(window) != state.id || !IsWindowVisible(window)) {
            continue;
        }
        restoreTaskbarButton(window);
        restoreAutomaticWindow(window);
    }
    managed_.clear();
}
