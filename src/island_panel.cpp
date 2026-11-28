#include "island_panel.h"

#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>

namespace {

constexpr wchar_t panelClass[] = L"AppHelper.WindowIsland";
constexpr UINT redrawMessage = WM_APP + 1;
constexpr UINT_PTR animationTimer = 1;

int centerX(const RECT& area) {
    return area.left + (area.right - area.left) / 2;
}

TOOLINFOW tooltipInfo(HWND owner) {
    TOOLINFOW item{};
    item.cbSize = sizeof(item);
    item.uFlags = TTF_TRACK | TTF_ABSOLUTE;
    item.hwnd = owner;
    item.uId = 1;
    return item;
}

} // namespace

bool IslandPanel::registerClass(HINSTANCE instance, HICON icon) {
    WNDCLASSW type{};
    type.lpfnWndProc = windowProcedure;
    type.hInstance = instance;
    type.hIcon = icon;
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    type.lpszClassName = panelClass;
    return RegisterClassW(&type) != 0;
}

bool IslandPanel::create(HINSTANCE instance, HWND controller, HMONITOR monitor, const MONITORINFO& info) {
    controller_ = controller;
    window_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                              panelClass, productName, WS_POPUP, centerX(info.rcWork), info.rcWork.top,
                              1, 1, nullptr, nullptr, instance, this);
    if (!window_) {
        return false;
    }
    setMonitorInfo(monitor, info);
    return true;
}

IslandPanel::~IslandPanel() {
    if (tooltip_) {
        DestroyWindow(tooltip_);
    }
    if (window_) {
        SetWindowLongPtrW(window_, GWLP_USERDATA, 0);
        DestroyWindow(window_);
    }
}

void IslandPanel::setMonitorInfo(HMONITOR monitor, const MONITORINFO& info) {
    if (EqualRect(&workArea_, &info.rcWork) && EqualRect(&monitorArea_, &info.rcMonitor)) {
        return;
    }
    workArea_ = info.rcWork;
    monitorArea_ = info.rcMonitor;
    layoutChanged_ = true;
    if (MonitorFromWindow(window_, MONITOR_DEFAULTTONULL) != monitor) {
        SetWindowPos(window_, nullptr, centerX(workArea_), workArea_.top, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    }
}

bool IslandPanel::inRevealZone(POINT point) const {
    if (!PtInRect(&monitorArea_, point)) {
        return false;
    }
    const UINT dpi = std::max(96u, GetDpiForWindow(window_));
    const int center = centerX(workArea_);
    const int halfWidth = MulDiv(100, dpi, 96);
    const int depth = MulDiv(8, dpi, 96);
    if (point.x >= center - halfWidth && point.x < center + halfWidth &&
        (point.y < monitorArea_.top + depth || (point.y >= workArea_.top && point.y < workArea_.top + depth))) {
        return true;
    }
    return !view_.expanded() && IsWindowVisible(window_) && ScreenToClient(window_, &point) &&
           view_.hitTest(point).kind == IslandHit::Expand;
}

bool IslandPanel::containsPointer(POINT point) const {
    RECT panel{};
    if (!GetWindowRect(window_, &panel)) {
        return inRevealZone(point);
    }
    const UINT dpi = std::max(96u, GetDpiForWindow(window_));
    const int margin = MulDiv(6, dpi, 96);
    InflateRect(&panel, margin, margin);
    if (PtInRect(&panel, point) || inRevealZone(point)) {
        return true;
    }
    const int center = centerX(workArea_);
    const int halfWidth = MulDiv(100, dpi, 96);
    return PtInRect(&monitorArea_, point) && point.y < panel.top &&
           point.x >= center - halfWidth && point.x < center + halfWidth;
}

void IslandPanel::update(MonitorWindows windows, bool animate, const IslandSettings& settings) {
    const bool countChanged = view_.minimizedCount() != windows.minimized.size();
    const bool entriesChanged = view_.setEntries(std::move(windows.minimized));
    const bool settingsChanged = view_.setSettings(settings);
    const bool fullScreen = coversMonitor(windows.visibleWindow.handle, monitorArea_);
    const bool stateChanged = animate_ != animate || fullScreen_ != fullScreen || settingsChanged;
    if (entriesChanged || settingsChanged) {
        hideTooltip();
    }
    animate_ = animate;
    fullScreen_ = fullScreen;
    if (layoutChanged_ || stateChanged || (view_.expanded() ? entriesChanged : countChanged)) {
        render();
    }
}

void IslandPanel::setSettings(const IslandSettings& settings) {
    if (view_.setSettings(settings)) {
        hideTooltip();
        render();
    }
}

void IslandPanel::setLevels(const std::vector<AudioLevel>& levels) {
    if (view_.setLevels(levels) && mixerOpen()) {
        render();
    }
}

void IslandPanel::setExpanded(bool expanded) {
    endSliderDrag();
    hideTooltip();
    view_.setExpanded(expanded);
    render();
}

void IslandPanel::showSettings(bool open) {
    if (view_.expanded() && view_.settingsOpen() != open) {
        hideTooltip();
        view_.setSettingsOpen(open);
        command(IslandCommand::TabChanged);
        render();
    }
}

void IslandPanel::render() {
    layoutChanged_ = false;
    if (!view_.expanded() && (!view_.showCompact() || fullScreen_)) {
        if (animating_) {
            KillTimer(window_, animationTimer);
            animating_ = false;
        }
        if (IsWindowVisible(window_)) {
            ShowWindow(window_, SW_HIDE);
        }
        view_.resetAnimation();
        return;
    }

    const float scale = std::max(96u, GetDpiForWindow(window_)) / 96.0f;
    const bool moreFrames = view_.draw(window_, workArea_, scale, animate_);
    if (moreFrames && !animating_) {
        animating_ = SetTimer(window_, animationTimer, 15, nullptr) != 0;
    } else if (!moreFrames && animating_) {
        KillTimer(window_, animationTimer);
        animating_ = false;
    }
    if (!IsWindowVisible(window_)) {
        ShowWindow(window_, SW_SHOWNOACTIVATE);
    }
}

void IslandPanel::command(IslandCommand action, int value) const {
    SendMessageW(controller_, islandCommandMessage, MAKEWPARAM(static_cast<WORD>(action), value),
                 reinterpret_cast<LPARAM>(window_));
}

void IslandPanel::changeTab(IslandTab tab) {
    if (!view_.settingsOpen() && view_.showMixer() && view_.tab() != tab) {
        hideTooltip();
        view_.setTab(tab);
        command(IslandCommand::TabChanged);
        render();
    }
}

void IslandPanel::beginSliderDrag(IslandHit hit, POINT point) {
    if (hit.kind == IslandHit::Volume) {
        const auto* level = view_.level(hit.index);
        if (!level) {
            return;
        }
        volumeTarget_ = level->key;
    }
    drag_ = hit;
    dragValue_ = -1;
    SetCapture(window_);
    moveSlider(point);
}

void IslandPanel::moveSlider(POINT point) {
    const int value = view_.sliderValue(drag_, point);
    if (value < 0 || value == dragValue_) {
        return;
    }
    dragValue_ = value;
    command(drag_.kind == IslandHit::Opacity ? IslandCommand::Opacity : IslandCommand::Volume, value);
}

void IslandPanel::endSliderDrag() {
    drag_ = {};
    if (GetCapture() == window_) {
        ReleaseCapture();
    }
}

void IslandPanel::showTooltip(std::wstring_view label, POINT position) {
    if (label.empty()) {
        return;
    }

    auto item = tooltipInfo(window_);
    if (!tooltip_) {
        tooltip_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE, TOOLTIPS_CLASSW, nullptr,
                                   WS_POPUP | TTS_NOPREFIX, 0, 0, 0, 0, window_, nullptr,
                                   GetModuleHandleW(nullptr), nullptr);
        if (!tooltip_) {
            return;
        }
        item.lpszText = tooltipText_.data();
        SendMessageW(tooltip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&item));
        SendMessageW(tooltip_, TTM_SETMAXTIPWIDTH, 0, 340);
    }

    tooltipText_ = label;
    item.lpszText = tooltipText_.data();
    SendMessageW(tooltip_, TTM_UPDATETIPTEXTW, 0, reinterpret_cast<LPARAM>(&item));
    ClientToScreen(window_, &position);
    SendMessageW(tooltip_, TTM_TRACKPOSITION, 0, MAKELPARAM(position.x + 10, position.y + 20));
    SendMessageW(tooltip_, TTM_TRACKACTIVATE, TRUE, reinterpret_cast<LPARAM>(&item));
}

void IslandPanel::hideTooltip() {
    if (tooltip_) {
        auto item = tooltipInfo(window_);
        SendMessageW(tooltip_, TTM_TRACKACTIVATE, FALSE, reinterpret_cast<LPARAM>(&item));
    }
}

LRESULT CALLBACK IslandPanel::windowProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* panel = reinterpret_cast<IslandPanel*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        panel = static_cast<IslandPanel*>(create->lpCreateParams);
        panel->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(panel));
    }
    return panel ? panel->handleMessage(window, message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
}

LRESULT IslandPanel::handleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_ACTIVATE:
        if (view_.expanded()) {
            command(LOWORD(wParam) != WA_INACTIVE ? IslandCommand::Activate : IslandCommand::Deactivate);
        }
        break;
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_MOUSEMOVE: {
        const POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        if (drag_.kind != IslandHit::None) {
            moveSlider(point);
            return 0;
        }
        const auto hit = view_.hitTest(point);
        const bool changed = view_.setHover(hit);
        if (!mouseTracking_ || changed) {
            const bool showTip = hit.kind == IslandHit::Gear || hit.kind == IslandHit::PanelPin || hit.kind == IslandHit::Pin ||
                                 (view_.iconsOnly() && hit.kind == IslandHit::Window);
            const DWORD flags = TME_LEAVE | (showTip ? TME_HOVER : 0);
            TRACKMOUSEEVENT track{sizeof(track), flags, window, 450};
            mouseTracking_ = TrackMouseEvent(&track) != FALSE;
        }
        if (changed) {
            hideTooltip();
            render();
        }
        return 0;
    }
    case WM_MOUSEHOVER: {
        const POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        const auto hit = view_.hitTest(point);
        if (hit.kind == IslandHit::Gear) {
            showTooltip(view_.labels().settings, point);
        } else if (hit.kind == IslandHit::PanelPin) {
            showTooltip(pinned() ? view_.labels().unpinPanel : view_.labels().pinPanel, point);
        } else if (hit.kind == IslandHit::Pin) {
            if (const auto* entry = view_.entry(hit.index)) {
                showTooltip(entry->pinned ? view_.labels().unpinWindow : view_.labels().pinWindow, point);
            }
        } else if (view_.iconsOnly() && hit.kind == IslandHit::Window) {
            if (const auto* entry = view_.entry(hit.index)) {
                showTooltip(entry->title, point);
            }
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        mouseTracking_ = false;
        hideTooltip();
        if (view_.setHover({})) {
            render();
        }
        return 0;
    case WM_LBUTTONDOWN: {
        const POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        const auto hit = view_.hitTest(point);
        if (hit.kind != IslandHit::None && hit.kind != IslandHit::Expand && hit.kind != IslandHit::Collapse &&
            hit.kind != IslandHit::Window) {
            SetForegroundWindow(window);
        }
        if (hit.kind == IslandHit::Opacity || hit.kind == IslandHit::Volume) {
            beginSliderDrag(hit, point);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        const POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        if (drag_.kind != IslandHit::None) {
            moveSlider(point);
            endSliderDrag();
            return 0;
        }
        const auto hit = view_.hitTest(point);
        switch (hit.kind) {
        case IslandHit::Expand: command(IslandCommand::Open); break;
        case IslandHit::Collapse: command(IslandCommand::Close); break;
        case IslandHit::Gear: showSettings(!view_.settingsOpen()); break;
        case IslandHit::PanelPin:
            hideTooltip();
            view_.setPinned(!pinned());
            render();
            break;
        case IslandHit::Tab: changeTab(static_cast<IslandTab>(hit.index)); break;
        case IslandHit::Window: command(IslandCommand::Restore, hit.index); break;
        case IslandHit::Pin: command(IslandCommand::Pin, hit.index); break;
        case IslandHit::AutoMinimize: command(IslandCommand::AutoMinimize); break;
        case IslandHit::ShowMixer: command(IslandCommand::ShowMixer); break;
        case IslandHit::ShowCompact: command(IslandCommand::ShowCompact); break;
        case IslandHit::Quit: command(IslandCommand::Quit); break;
        case IslandHit::Color: command(IslandCommand::Color); break;
        case IslandHit::Size: command(IslandCommand::Size, hit.index); break;
        case IslandHit::WindowMode: command(IslandCommand::WindowMode, hit.index); break;
        case IslandHit::Language: command(IslandCommand::Language, hit.index); break;
        default: break;
        }
        return 0;
    }
    case WM_CAPTURECHANGED:
        drag_ = {};
        return 0;
    case WM_CANCELMODE:
        endSliderDrag();
        return 0;
    case WM_RBUTTONUP:
        command(IslandCommand::Menu);
        return 0;
    case WM_MOUSEWHEEL:
        if (view_.expanded() && drag_.kind == IslandHit::None) {
            hideTooltip();
            view_.scroll(GET_WHEEL_DELTA_WPARAM(wParam) > 0 ? -1 : 1);
            POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            ScreenToClient(window, &point);
            view_.setHover(view_.hitTest(point));
            render();
        }
        return 0;
    case WM_KEYDOWN:
        if (view_.expanded()) {
            if (wParam == VK_ESCAPE) {
                if (view_.settingsOpen()) {
                    showSettings(false);
                } else {
                    command(IslandCommand::Close);
                }
            } else if (wParam == VK_OEM_COMMA && GetKeyState(VK_CONTROL) < 0) {
                showSettings(!view_.settingsOpen());
            } else if (wParam == VK_TAB) {
                changeTab(view_.tab() == IslandTab::Windows ? IslandTab::Audio : IslandTab::Windows);
            } else if (wParam == VK_RETURN && !view_.settingsOpen() && view_.tab() == IslandTab::Windows && view_.selection() >= 0) {
                command(IslandCommand::Restore, view_.selection());
            } else if (wParam == VK_UP || wParam == VK_DOWN || wParam == VK_LEFT || wParam == VK_RIGHT) {
                view_.moveSelection((wParam == VK_RIGHT) - (wParam == VK_LEFT), (wParam == VK_DOWN) - (wParam == VK_UP));
                render();
            }
        }
        return 0;
    case WM_DPICHANGED:
        PostMessageW(window, redrawMessage, 0, 0);
        return 0;
    case redrawMessage:
    case WM_TIMER:
        render();
        return 0;
    case WM_CLOSE:
        command(IslandCommand::Quit);
        return 0;
    case WM_NCDESTROY:
        window_ = nullptr;
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}
