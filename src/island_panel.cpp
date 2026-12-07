#include "island_panel.h"
#include "telegram_reply.h"
#include "whatsapp_reply.h"

#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

constexpr wchar_t panelClass[] = L"AppHelper.WindowIsland";
constexpr UINT redrawMessage = WM_APP + 1;
constexpr UINT_PTR animationTimer = 1;
constexpr UINT_PTR bannerTimer = 2;
constexpr UINT_PTR tabHoverTimer = 3;
constexpr UINT bannerDuration = 4800;
constexpr UINT tabHoverDelay = 120;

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
    type.style = CS_DBLCLKS;
    type.lpfnWndProc = windowProcedure;
    type.hInstance = instance;
    type.hIcon = icon;
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    type.lpszClassName = panelClass;
    return RegisterClassW(&type) != 0;
}

bool IslandPanel::create(HINSTANCE instance, HWND controller, HMONITOR monitor, const MONITORINFO& info) {
    controller_ = controller;
    const POINT anchor = view_.position(info.rcWork, {1, 1});
    window_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                              panelClass, productName, WS_POPUP, anchor.x, anchor.y,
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
        const POINT anchor = view_.position(workArea_, {1, 1});
        SetWindowPos(window_, nullptr, anchor.x, anchor.y, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    }
    endLayoutDrag(false);
}

RECT IslandPanel::edgeZone() const {
    const UINT dpi = std::max(96u, GetDpiForWindow(window_));
    const LONG length = MulDiv(200, dpi, 96);
    const LONG depth = MulDiv(8, dpi, 96);
    const bool vertical = isSideEdge(view_.edge());
    const SIZE size{std::min(vertical ? depth : length, workArea_.right - workArea_.left),
                    std::min(vertical ? length : depth, workArea_.bottom - workArea_.top)};
    const POINT anchor = view_.position(workArea_, size);
    return {anchor.x, anchor.y, anchor.x + size.cx, anchor.y + size.cy};
}

bool IslandPanel::inRevealZone(POINT point) const {
    if (view_.hasBanner() || !PtInRect(&monitorArea_, point)) {
        return false;
    }
    POINT local = point;
    if (!view_.expanded() && IsWindowVisible(window_) && ScreenToClient(window_, &local)) {
        const auto hit = view_.hitTest(local).kind;
        if (hit == IslandHit::NotificationTab || hit == IslandHit::Battery || hit == IslandHit::BatteryOverflow) return false;
        if (hit == IslandHit::Expand) return true;
    }
    const RECT zone = edgeZone();
    RECT outerZone = zone;
    switch (view_.edge()) {
    case IslandEdge::Top: OffsetRect(&outerZone, 0, monitorArea_.top - zone.top); break;
    case IslandEdge::Bottom: OffsetRect(&outerZone, 0, monitorArea_.bottom - zone.bottom); break;
    case IslandEdge::Left: OffsetRect(&outerZone, monitorArea_.left - zone.left, 0); break;
    case IslandEdge::Right: OffsetRect(&outerZone, monitorArea_.right - zone.right, 0); break;
    }
    return PtInRect(&zone, point) || PtInRect(&outerZone, point);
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
    if (!PtInRect(&monitorArea_, point)) return false;
    const RECT zone = edgeZone();
    switch (view_.edge()) {
    case IslandEdge::Top: return point.x >= zone.left && point.x < zone.right && point.y < panel.top;
    case IslandEdge::Bottom: return point.x >= zone.left && point.x < zone.right && point.y >= panel.bottom;
    case IslandEdge::Left: return point.y >= zone.top && point.y < zone.bottom && point.x < panel.left;
    case IslandEdge::Right: return point.y >= zone.top && point.y < zone.bottom && point.x >= panel.right;
    }
    return false;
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
    if (view_.hasBanner() && (fullScreen_ || !view_.canKeepBanner())) clearBanner();
    if (layoutChanged_ || stateChanged || (view_.expanded() ? entriesChanged : countChanged)) {
        render();
    }
}

void IslandPanel::setSettings(const IslandSettings& settings) {
    if (view_.setSettings(settings)) {
        if (view_.hasBanner() && !view_.canKeepBanner()) clearBanner();
        hideTooltip();
        render();
    }
}

void IslandPanel::setLevels(const std::vector<AudioLevel>& levels) {
    if (view_.setLevels(levels) && mixerOpen()) {
        render();
    }
}

void IslandPanel::setMedia(std::shared_ptr<const MediaTrack> track) {
    const auto* previous = view_.media();
    const auto revision = previous ? previous->revision : 0;
    const bool playing = previous && previous->playing;
    const auto favorite = previous ? previous->favorite : MediaFavorite::Unknown;
    if (!view_.setMedia(std::move(track))) return;
    const auto* current = view_.media();
    const bool playingChanged = playing != (current && current->playing);
    const bool trackChanged = revision != (current ? current->revision : 0);
    if (drag_.kind == IslandHit::MediaSeek && (trackChanged || !current || !current->canSeek)) {
        endSliderDrag();
    }
    if (view_.settingsOpen()) return;
    const bool mediaTab = mediaOpen();
    if (mediaTab && (trackChanged || playingChanged || (current && current->favorite != favorite))) hideTooltip();
    if (mediaTab || playingChanged) render();
}

void IslandPanel::setBatteries(std::shared_ptr<const std::vector<WirelessBattery>> batteries) {
    if (view_.setBatteries(std::move(batteries)) && !view_.expanded() && !view_.hasBanner()) {
        hideTooltip();
        render();
    }
}

void IslandPanel::setNotifications(std::shared_ptr<const NotificationSnapshot> snapshot) {
    const bool hadNotifications = view_.notificationCount() != 0;
    const bool hadBanner = view_.hasBanner();
    if (!view_.setNotifications(std::move(snapshot))) return;
    if (hadBanner && !view_.hasBanner()) {
        clearBanner();
        hideTooltip();
        render();
        return;
    }
    if (notificationsOpen() || hadBanner) {
        hideTooltip();
        render();
    } else if (!view_.settingsOpen() && hadNotifications != (view_.notificationCount() != 0)) {
        render();
    }
}

void IslandPanel::setMutedCount(std::size_t count) {
    if (view_.setMutedCount(count)) render();
}

void IslandPanel::dismissBanner() {
    KillTimer(window_, bannerTimer);
    bannerUntil_ = 0;
    view_.closeBanner();
    hideTooltip();
    render();
}

void IslandPanel::announce(const AppNotification& item) {
    if (replyOpen() || fullScreen_ || !view_.canShowBanner(item) || !SetTimer(window_, bannerTimer, bannerDuration, nullptr)) return;
    bannerUntil_ = GetTickCount64() + bannerDuration;
    hideTooltip();
    view_.showBanner(item);
    render();
}

void IslandPanel::clearBanner() {
    KillTimer(window_, bannerTimer);
    bannerUntil_ = 0;
    view_.clearBanner();
}

void IslandPanel::setExpanded(bool expanded) {
    cancelTabHover();
    endLayoutDrag(false);
    endSliderDrag();
    hideTooltip();
    if (view_.hasBanner()) clearBanner();
    closeReply();
    view_.setExpanded(expanded);
    render();
}

void IslandPanel::showSettings(bool open) {
    if (view_.expanded() && view_.settingsOpen() != open) {
        cancelTabHover();
        endLayoutDrag(false);
        endSliderDrag();
        hideTooltip();
        closeReply();
        view_.setSettingsOpen(open);
        command(IslandCommand::TabChanged);
        render();
    }
}

void IslandPanel::render() {
    layoutChanged_ = false;
    if (replyOpen() && !view_.replyNotification()) closeReply();
    if (!view_.expanded() && ((!view_.showCompact() && !view_.hasBanner()) || fullScreen_)) {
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
    const bool moreFrames = view_.draw(window_, workArea_, scale, animate_, replyOpen() ? &replyEditor_ : nullptr);
    if (moreFrames && !animating_) {
        animating_ = SetTimer(window_, animationTimer, 15, nullptr) != 0;
    } else if (!moreFrames && animating_) {
        KillTimer(window_, animationTimer);
        animating_ = false;
    }
    if (!view_.expanded() && !view_.showCompact() && !view_.hasBanner()) {
        ShowWindow(window_, SW_HIDE);
    } else if (!IsWindowVisible(window_)) {
        ShowWindow(window_, SW_SHOWNOACTIVATE);
    }
}

void IslandPanel::startReply(const AppNotification& item) {
    if (replyOpen() || item.reply == NotificationReply::None) return;
    const int limit = item.reply == NotificationReply::Telegram ? telegram_reply::maxTextLength : whatsapp_reply::maxTextLength;
    if (!replyEditor_.open(window_, limit)) return;
    cancelTabHover();
    hideTooltip();
    view_.setReply(item.key());
    if (view_.banner()) {
        KillTimer(window_, bannerTimer);
        bannerUntil_ = 0;
    }
    render();
    SetForegroundWindow(window_);
    replyEditor_.focus();
}

void IslandPanel::closeReply() {
    if (!replyOpen()) return;
    view_.setReply(std::nullopt);
    replySending_ = false;
    replyEditor_.close();
    if (view_.banner() && !bannerUntil_) {
        if (SetTimer(window_, bannerTimer, bannerDuration, nullptr)) bannerUntil_ = GetTickCount64() + bannerDuration;
        else view_.closeBanner();
    }
}

void IslandPanel::submitReply() {
    if (replySending_ || !view_.replyNotification() || replyEditor_.text().find_first_not_of(L" \t\r\n") == std::wstring::npos) return;
    replySending_ = true;
    view_.setReplyReady(false);
    EnableWindow(replyEditor_.handle(), FALSE);
    hideTooltip();
    render();
    command(IslandCommand::SendNotificationReply);
}

void IslandPanel::finishReply(bool sent) {
    if (!replySending_) return;
    if (sent) {
        closeReply();
    } else {
        replySending_ = false;
        EnableWindow(replyEditor_.handle(), TRUE);
        view_.setReplyReady(true);
        view_.setReplyError(true);
        replyEditor_.focus();
    }
    render();
}

void IslandPanel::command(IslandCommand action, int value) const {
    SendMessageW(controller_, islandCommandMessage, MAKEWPARAM(static_cast<WORD>(action), value),
                 reinterpret_cast<LPARAM>(window_));
}

void IslandPanel::applyColor(COLORREF color) const {
    SendMessageW(controller_, islandColorMessage, color, reinterpret_cast<LPARAM>(window_));
}

void IslandPanel::changeTab(IslandTab tab) {
    if (view_.expanded() && !view_.settingsOpen() && (tab != IslandTab::Audio || view_.showMixer()) && view_.tab() != tab) {
        cancelTabHover();
        endSliderDrag();
        hideTooltip();
        closeReply();
        view_.setTab(tab);
        command(IslandCommand::TabChanged);
        render();
    }
}

void IslandPanel::scheduleTabHover(IslandHit hit) {
    const bool expanded = view_.expanded() && !view_.settingsOpen() && !replyOpen();
    const bool differentTab = expanded &&
        ((hit.kind == IslandHit::Tab && hit.index != static_cast<int>(view_.tab())) ||
         (hit.kind == IslandHit::NotificationTab && view_.tab() != IslandTab::Notifications));
    if (!differentTab) {
        cancelTabHover();
    } else if (hoverTab_ != hit) {
        const auto now = GetTickCount64();
        tabHoverAt_ = hit.kind == IslandHit::NotificationTab ? std::max(now + tabHoverDelay, bellClickUntil_) :
                      now + tabHoverDelay;
        hoverTab_ = hit;
        if (!SetTimer(window_, tabHoverTimer, static_cast<UINT>(tabHoverAt_ - now), nullptr)) cancelTabHover();
    }
}

void IslandPanel::cancelTabHover() {
    if (hoverTab_.kind == IslandHit::None) return;
    KillTimer(window_, tabHoverTimer);
    hoverTab_ = {};
}

void IslandPanel::applyTabHover(POINT point) {
    const auto target = hoverTab_;
    cancelTabHover();
    if (target.kind == IslandHit::None || view_.hitTest(point) != target) return;
    changeTab(target.kind == IslandHit::Tab ? static_cast<IslandTab>(target.index) : IslandTab::Notifications);
}

void IslandPanel::beginLayoutDrag(IslandHit hit, POINT point) {
    RECT frame{};
    POINT pointer = point;
    if (!GetWindowRect(window_, &frame) || frame.right <= frame.left || !ClientToScreen(window_, &pointer)) return;

    LayoutDrag drag{hit, pointer, frame};
    if (hit.kind == IslandHit::ResizeIsland) {
        const float width = static_cast<float>(frame.right - frame.left);
        const float pivotDistance = std::max(0.25f, std::abs(point.x / width - view_.horizontalAnchor()));
        drag.startScale = view_.renderedScale() * 9600 / std::max(96u, GetDpiForWindow(window_));
        drag.percentPerPixel = hit.index * drag.startScale / (width * pivotDistance);
    }
    hideTooltip();
    SetCapture(window_);
    if (GetCapture() == window_) layoutDrag_ = drag;
}

void IslandPanel::moveLayoutDrag(POINT point) {
    if (!layoutDrag_ || !ClientToScreen(window_, &point)) return;
    auto& drag = *layoutDrag_;
    const LONG dx = point.x - drag.start.x;
    const LONG dy = point.y - drag.start.y;
    const bool resizing = drag.action.kind == IslandHit::ResizeIsland;
    if (!drag.moved && std::abs(dx) < GetSystemMetrics(SM_CXDRAG) &&
        (resizing || std::abs(dy) < GetSystemMetrics(SM_CYDRAG))) return;

    drag.moved = true;
    if (resizing) {
        const int percent = std::clamp(static_cast<int>(std::lround(drag.startScale + dx * drag.percentPerPixel)),
                                       minimumScale, maximumScale);
        if (percent == drag.scalePercent) return;
        drag.scalePercent = percent;
        view_.setResizePreview(percent);
    } else {
        view_.setMovePreview(POINT{drag.frame.left + dx, drag.frame.top + dy});
    }
    render();
}

void IslandPanel::endLayoutDrag(bool commit, bool releaseCapture) {
    if (!layoutDrag_) return;
    const auto drag = *std::exchange(layoutDrag_, std::nullopt);
    const IslandEdge edge = view_.dropEdge();
    view_.setMovePreview(std::nullopt);
    view_.setResizePreview(std::nullopt);
    if (releaseCapture && GetCapture() == window_) ReleaseCapture();
    if (!drag.moved) return;

    if (commit && drag.action.kind == IslandHit::ResizeIsland) {
        command(IslandCommand::Size, drag.scalePercent);
    } else if (commit) {
        const float alongEdge = isSideEdge(edge) ? view_.verticalAnchor() : view_.horizontalAnchor();
        const int position = static_cast<int>(std::lround(alongEdge * edgePositionSteps));
        command(IslandCommand::Place, position * islandEdgeCount + static_cast<int>(edge));
    }
    render();
}

void IslandPanel::beginSliderDrag(IslandHit hit, POINT point) {
    const auto track = view_.sliderTrack(hit);
    POINT origin{};
    if (!track || !ClientToScreen(window_, &origin)) {
        return;
    }
    if (hit.kind == IslandHit::Volume) {
        const auto* level = view_.level(hit.index);
        if (!level) {
            return;
        }
        volumeTarget_ = level->key;
    }
    drag_ = hit;
    // Resizing or moving the island during a drag must leave the track under the original pointer path.
    dragTrack_ = {track->left + static_cast<float>(origin.x), track->right + static_cast<float>(origin.x)};
    dragValue_ = -1;
    SetCapture(window_);
    moveSlider(point);
}

void IslandPanel::moveSlider(POINT point) {
    if (!ClientToScreen(window_, &point)) {
        return;
    }
    const float fraction = std::clamp((static_cast<float>(point.x) - dragTrack_.left) / (dragTrack_.right - dragTrack_.left),
                                      0.0f, 1.0f);
    const int steps = drag_.kind == IslandHit::ColorChannel ? 255 :
                      drag_.kind == IslandHit::MediaSeek ? mediaSeekSteps : 100;
    const int value = static_cast<int>(std::lround(fraction * static_cast<float>(steps)));
    if (value == dragValue_) {
        return;
    }
    dragValue_ = value;
    switch (drag_.kind) {
    case IslandHit::Volume: command(IslandCommand::Volume, value); break;
    case IslandHit::MediaSeek:
        view_.setMediaSeekPreview(value);
        render();
        break;
    case IslandHit::Opacity: command(IslandCommand::Opacity, value); break;
    case IslandHit::ColorChannel: {
        const int shift = drag_.index * 8;
        const COLORREF mask = 0xffu << shift;
        applyColor((view_.paletteColor() & ~mask) | (static_cast<COLORREF>(value) << shift));
        break;
    }
    default: break;
    }
}

void IslandPanel::endSliderDrag(bool releaseCapture) {
    const bool seek = drag_.kind == IslandHit::MediaSeek;
    drag_ = {};
    if (releaseCapture && GetCapture() == window_) {
        ReleaseCapture();
    }
    if (seek) {
        view_.setMediaSeekPreview(std::nullopt);
        render();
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
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC:
        if (reinterpret_cast<HWND>(lParam) == replyEditor_.handle() && replyOpen()) {
            return reinterpret_cast<LRESULT>(replyEditor_.colors(reinterpret_cast<HDC>(wParam)));
        }
        break;
    case WM_COMMAND:
        if (replyOpen() && reinterpret_cast<HWND>(lParam) == replyEditor_.handle() && HIWORD(wParam) == EN_CHANGE) {
            view_.setReplyReady(replyEditor_.text().find_first_not_of(L" \t\r\n") != std::wstring::npos);
            view_.setReplyError(false);
            return 0;
        }
        break;
    case replyRedrawMessage:
        if (replyOpen()) render();
        return 0;
    case replySubmitMessage:
        submitReply();
        return 0;
    case replyCancelMessage:
        if (replyOpen() && !replySending_) {
            closeReply();
            render();
        }
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT) {
            POINT pointer{};
            if (GetCursorPos(&pointer) && ScreenToClient(window, &pointer)) {
                const auto action = layoutDrag_ ? layoutDrag_->action.kind : view_.hitTest(pointer).kind;
                if (action == IslandHit::ReplyInput) {
                    SetCursor(LoadCursorW(nullptr, IDC_IBEAM));
                    return TRUE;
                }
                if (action == IslandHit::MoveIsland || action == IslandHit::ResizeIsland) {
                    SetCursor(LoadCursorW(nullptr, action == IslandHit::MoveIsland ? IDC_SIZEALL : IDC_SIZEWE));
                    return TRUE;
                }
            }
        }
        break;
    case WM_MOUSEMOVE: {
        const POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        if (layoutDrag_) {
            moveLayoutDrag(point);
            return 0;
        }
        if (drag_.kind != IslandHit::None) {
            moveSlider(point);
            return 0;
        }
        const auto hit = view_.hitTest(point);
        if (wParam & (MK_LBUTTON | MK_RBUTTON | MK_MBUTTON)) cancelTabHover();
        else scheduleTabHover(hit);
        const bool changed = view_.setHover(hit);
        if (!mouseTracking_ || changed) {
            const bool showTip = hit.kind == IslandHit::Gear || hit.kind == IslandHit::PanelPin || hit.kind == IslandHit::Pin ||
                                 hit.kind == IslandHit::MediaPrevious || hit.kind == IslandHit::MediaPlayPause ||
                                 hit.kind == IslandHit::MediaNext || hit.kind == IslandHit::MediaFavorite || hit.kind == IslandHit::NotificationTab ||
                                 hit.kind == IslandHit::DismissNotification || hit.kind == IslandHit::NotificationBanner ||
                                 hit.kind == IslandHit::NotificationRow || hit.kind == IslandHit::DismissNotificationBanner ||
                                 hit.kind == IslandHit::ReplyNotification || hit.kind == IslandHit::ReplyNotificationBanner ||
                                 hit.kind == IslandHit::SendReply || hit.kind == IslandHit::CancelReply ||
                                 hit.kind == IslandHit::Battery || hit.kind == IslandHit::BatteryOverflow ||
                                 (isSideEdge(view_.edge()) && hit.kind == IslandHit::Tab) ||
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
        } else if (hit.kind == IslandHit::Tab && isSideEdge(view_.edge())) {
            showTooltip(view_.tabLabel(static_cast<IslandTab>(hit.index)), point);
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
        } else if (hit.kind == IslandHit::MediaPrevious) {
            showTooltip(view_.labels().previousTrack, point);
        } else if (hit.kind == IslandHit::MediaPlayPause) {
            const auto* track = openMediaTrack();
            if (track) showTooltip(track->playing ? view_.labels().pause : view_.labels().play, point);
        } else if (hit.kind == IslandHit::MediaNext) {
            showTooltip(view_.labels().nextTrack, point);
        } else if (hit.kind == IslandHit::MediaFavorite) {
            showTooltip(view_.mediaFavoriteHint(), point);
        } else if (hit.kind == IslandHit::NotificationTab) {
            const auto hint = view_.notificationBellHint();
            showTooltip(isSideEdge(view_.edge()) ? std::wstring(view_.tabLabel(IslandTab::Notifications)) + L"\r\n" + hint : hint, point);
        } else if (hit.kind == IslandHit::Battery || hit.kind == IslandHit::BatteryOverflow) {
            showTooltip(view_.batteryHint(hit.index), point);
        } else if (hit.kind == IslandHit::NotificationBanner) {
            showTooltip(view_.labels().openNotificationApp, point);
        } else if (hit.kind == IslandHit::ReplyNotification || hit.kind == IslandHit::ReplyNotificationBanner) {
            const auto* item = hit.kind == IslandHit::ReplyNotificationBanner ? view_.banner() : view_.notification(hit.index);
            if (item) showTooltip(item->reply == NotificationReply::Telegram ? view_.labels().replyToTelegram : view_.labels().replyInZen, point);
        } else if (hit.kind == IslandHit::SendReply) {
            if (const auto* item = view_.replyNotification()) {
                const auto& labels = view_.labels();
                const wchar_t* hint = item->reply == NotificationReply::WhatsAppZen ? labels.replyOpenZen : labels.replySend;
                if (view_.replyError()) {
                    switch (item->reply) {
                    case NotificationReply::Telegram: hint = labels.replyTelegramUnavailable; break;
                    case NotificationReply::WhatsAppDesktop: hint = labels.replyWhatsAppDesktopUnavailable; break;
                    case NotificationReply::WhatsAppZen: hint = labels.replyZenUnavailable; break;
                    case NotificationReply::None: break;
                    }
                }
                showTooltip(hint, point);
            }
        } else if (hit.kind == IslandHit::CancelReply) {
            showTooltip(view_.labels().replyCancel, point);
        } else if (hit.kind == IslandHit::DismissNotification || hit.kind == IslandHit::DismissNotificationBanner) {
            const auto* item = hit.kind == IslandHit::DismissNotification ? view_.notification(hit.index) : view_.banner();
            showTooltip(item && item->isLocal() ? view_.labels().dismiss : view_.labels().dismissNotification, point);
        } else if (hit.kind == IslandHit::NotificationRow) {
            if (const auto* notification = view_.notification(hit.index)) {
                std::wstring preview = notification->title;
                if (!notification->body.empty()) {
                    if (!preview.empty()) preview += L"\r\n";
                    preview += notification->body;
                }
                showTooltip(preview, point);
            }
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        mouseTracking_ = false;
        bellClickUntil_ = 0;
        cancelTabHover();
        hideTooltip();
        if (view_.setHover({})) {
            render();
        }
        return 0;
    case WM_LBUTTONDBLCLK: {
        const POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        if (view_.hitTest(point).kind == IslandHit::NotificationTab) {
            cancelTabHover();
            if (std::exchange(bellClickUntil_, 0)) {
                hideTooltip();
                command(IslandCommand::ToggleQuietNotifications);
            }
            return 0;
        }
        [[fallthrough]];
    }
    case WM_LBUTTONDOWN: {
        const POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        const auto hit = view_.hitTest(point);
        cancelTabHover();
        bellClickUntil_ = hit.kind == IslandHit::NotificationTab ? GetTickCount64() + GetDoubleClickTime() : 0;
        pressedNotification_.reset();
        pressedNotificationAction_ = hit.kind;
        pressedFavoriteRevision_ = 0;
        if (hit.kind == IslandHit::ReplyInput) {
            if (!replySending_) {
                SetForegroundWindow(window_);
                replyEditor_.click(point, message, wParam);
            }
            return 0;
        }
        if (hit.kind == IslandHit::MediaFavorite) {
            if (const auto* track = openMediaTrack(); track && !favoriteBusy(track->favorite)) {
                pressedFavoriteRevision_ = track->revision;
                saveFavorite_ = track->favorite != MediaFavorite::Saved;
            }
        }
        if (hit.kind == IslandHit::NotificationBanner || hit.kind == IslandHit::DismissNotificationBanner ||
            hit.kind == IslandHit::ReplyNotificationBanner) {
            if (const auto* item = view_.banner()) pressedNotification_ = item->key();
        } else if (hit.kind == IslandHit::NotificationRow || hit.kind == IslandHit::DismissNotification ||
                   hit.kind == IslandHit::ReplyNotification) {
            if (const auto* item = view_.notification(hit.index)) {
                pressedNotification_ = item->key();
            }
        } else if (hit.kind == IslandHit::SendReply || hit.kind == IslandHit::CancelReply) {
            if (const auto* item = view_.replyNotification()) pressedNotification_ = item->key();
        }
        if (hit.kind != IslandHit::None && hit.kind != IslandHit::Expand && hit.kind != IslandHit::Collapse &&
            hit.kind != IslandHit::Window && hit.kind != IslandHit::Tab &&
            hit.kind != IslandHit::Battery && hit.kind != IslandHit::BatteryOverflow &&
            hit.kind != IslandHit::NotificationTab && hit.kind != IslandHit::NotificationBanner &&
            hit.kind != IslandHit::DismissNotificationBanner) {
            SetForegroundWindow(window);
        }
        if (hit.kind == IslandHit::MoveIsland || hit.kind == IslandHit::ResizeIsland) {
            beginLayoutDrag(hit, point);
        } else if (hit.kind == IslandHit::Opacity || hit.kind == IslandHit::Volume ||
            hit.kind == IslandHit::ColorChannel || hit.kind == IslandHit::MediaSeek) {
            beginSliderDrag(hit, point);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        const POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        const auto pressed = pressedNotification_;
        pressedNotification_.reset();
        const auto pressedAction = std::exchange(pressedNotificationAction_, IslandHit::None);
        const auto favoriteRevision = std::exchange(pressedFavoriteRevision_, 0);
        if (layoutDrag_) {
            moveLayoutDrag(point);
            endLayoutDrag(true);
            return 0;
        }
        if (drag_.kind != IslandHit::None) {
            moveSlider(point);
            if (drag_.kind == IslandHit::MediaSeek && dragValue_ >= 0) {
                command(IslandCommand::MediaSeek, dragValue_);
            }
            endSliderDrag();
            return 0;
        }
        const auto hit = view_.hitTest(point);
        if (hit.kind != IslandHit::NotificationTab) bellClickUntil_ = 0;
        switch (hit.kind) {
        case IslandHit::Collapse: command(IslandCommand::Close); break;
        case IslandHit::Gear: showSettings(!view_.settingsOpen()); break;
        case IslandHit::PanelPin:
            hideTooltip();
            view_.setPinned(!pinned());
            render();
            break;
        case IslandHit::EnableNotifications: command(IslandCommand::EnableNotifications); break;
        case IslandHit::DisableNotifications: command(IslandCommand::DisableNotifications); break;
        case IslandHit::NotificationSettings: command(IslandCommand::NotificationSettings); break;
        case IslandHit::ClearNotifications:
            if (pressedAction == hit.kind) command(IslandCommand::ClearNotifications);
            break;
        case IslandHit::SendReply:
        case IslandHit::CancelReply:
            if (const auto* item = view_.replyNotification();
                item && pressed && item->key() == *pressed && hit.kind == pressedAction && !replySending_) {
                if (hit.kind == IslandHit::SendReply) submitReply();
                else {
                    closeReply();
                    render();
                }
            }
            break;
        case IslandHit::NotificationBanner:
        case IslandHit::DismissNotificationBanner:
        case IslandHit::ReplyNotificationBanner:
            if (const auto* item = view_.banner();
                item && pressed && item->key() == *pressed && hit.kind == pressedAction) {
                if (hit.kind == IslandHit::ReplyNotificationBanner) startReply(*item);
                else command(hit.kind == IslandHit::NotificationBanner ? IslandCommand::OpenNotificationBanner :
                             IslandCommand::DismissNotificationBanner);
            }
            break;
        case IslandHit::NotificationRow:
        case IslandHit::DismissNotification:
        case IslandHit::ReplyNotification:
            if (const auto* item = view_.notification(hit.index);
                item && pressed && item->key() == *pressed && hit.kind == pressedAction) {
                if (hit.kind == IslandHit::DismissNotification) command(IslandCommand::DismissNotification, hit.index);
                else if (hit.kind == IslandHit::ReplyNotification) startReply(*item);
                else if (!item->appId.empty()) command(IslandCommand::OpenNotificationApp, hit.index);
            }
            break;
        case IslandHit::Window: command(IslandCommand::Restore, hit.index); break;
        case IslandHit::Pin: command(IslandCommand::Pin, hit.index); break;
        case IslandHit::AutoMinimize: command(IslandCommand::AutoMinimize); break;
        case IslandHit::ShowMixer: command(IslandCommand::ShowMixer); break;
        case IslandHit::ShowCompact: command(IslandCommand::ShowCompact); break;
        case IslandHit::HideWindowsBanners: command(IslandCommand::HideWindowsBanners); break;
        case IslandHit::Quit: command(IslandCommand::Quit); break;
        case IslandHit::SettingsPage:
            view_.setSettingsPage(static_cast<IslandSettingsPage>(hit.index));
            render();
            break;
        case IslandHit::SettingsDetail:
            view_.setSettingsDetail(static_cast<IslandSettingsDetail>(hit.index));
            render();
            break;
        case IslandHit::Theme: command(IslandCommand::Theme, hit.index); break;
        case IslandHit::Swatch: applyColor(view_.swatches()[hit.index]); break;
        case IslandHit::AutomaticTextColor: applyColor(CLR_INVALID); break;
        case IslandHit::Font: command(IslandCommand::Font, hit.index); break;
        case IslandHit::WindowMode: command(IslandCommand::WindowMode, hit.index); break;
        case IslandHit::Language: command(IslandCommand::Language, hit.index); break;
        case IslandHit::MediaPrevious: command(IslandCommand::MediaPrevious); break;
        case IslandHit::MediaPlayPause: command(IslandCommand::MediaPlayPause); break;
        case IslandHit::MediaNext: command(IslandCommand::MediaNext); break;
        case IslandHit::MediaFavorite:
            if (const auto* track = openMediaTrack(); track && favoriteRevision && track->revision == favoriteRevision &&
                !favoriteBusy(track->favorite)) command(IslandCommand::MediaFavorite, saveFavorite_);
            break;
        default: break;
        }
        return 0;
    }
    case WM_CAPTURECHANGED:
        endLayoutDrag(false, false);
        endSliderDrag(false);
        return 0;
    case WM_CANCELMODE:
        cancelTabHover();
        bellClickUntil_ = 0;
        pressedNotification_.reset();
        pressedNotificationAction_ = IslandHit::None;
        pressedFavoriteRevision_ = 0;
        endLayoutDrag(false);
        endSliderDrag();
        return 0;
    case WM_RBUTTONUP:
        if (layoutDrag_) {
            endLayoutDrag(false);
            return 0;
        }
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
        if (replyOpen() && wParam == VK_ESCAPE && !replySending_) {
            closeReply();
            render();
            return 0;
        }
        if (layoutDrag_ && wParam == VK_ESCAPE) {
            endLayoutDrag(false);
            return 0;
        }
        if (view_.expanded()) {
            if (wParam == VK_ESCAPE) {
                if (view_.settingsDetail() != IslandSettingsDetail::Overview) {
                    view_.setSettingsDetail(IslandSettingsDetail::Overview);
                    render();
                } else if (view_.settingsOpen()) {
                    showSettings(false);
                } else {
                    command(IslandCommand::Close);
                }
            } else if (wParam == VK_OEM_COMMA && GetKeyState(VK_CONTROL) < 0) {
                showSettings(!view_.settingsOpen());
            } else if (wParam == VK_TAB) {
                switch (view_.tab()) {
                case IslandTab::Windows: changeTab(view_.showMixer() ? IslandTab::Audio : IslandTab::Media); break;
                case IslandTab::Audio: changeTab(IslandTab::Media); break;
                case IslandTab::Media: changeTab(IslandTab::Notifications); break;
                case IslandTab::Notifications: changeTab(IslandTab::Windows); break;
                }
            } else if (wParam == VK_SPACE && (lParam & (1L << 30)) == 0) {
                const auto* track = openMediaTrack();
                if (track && track->canPlayPause) command(IslandCommand::MediaPlayPause);
            } else if (wParam == VK_RETURN && !view_.settingsOpen() && view_.tab() == IslandTab::Windows && view_.selection() >= 0) {
                command(IslandCommand::Restore, view_.selection());
            } else if (wParam == VK_UP || wParam == VK_DOWN || wParam == VK_LEFT || wParam == VK_RIGHT) {
                const int vertical = (wParam == VK_DOWN) - (wParam == VK_UP);
                if (notificationsOpen()) view_.scroll(vertical);
                else view_.moveSelection((wParam == VK_RIGHT) - (wParam == VK_LEFT), vertical);
                render();
            }
        }
        return 0;
    case WM_DPICHANGED:
        endLayoutDrag(false);
        PostMessageW(window, redrawMessage, 0, 0);
        return 0;
    case redrawMessage:
        render();
        return 0;
    case WM_TIMER:
        if (wParam == tabHoverTimer) {
            if (GetTickCount64() < tabHoverAt_) return 0;
            POINT pointer{};
            if (GetCursorPos(&pointer) && ScreenToClient(window_, &pointer) &&
                GetAsyncKeyState(VK_LBUTTON) >= 0 && GetAsyncKeyState(VK_RBUTTON) >= 0 && GetAsyncKeyState(VK_MBUTTON) >= 0) {
                applyTabHover(pointer);
            } else {
                cancelTabHover();
            }
            return 0;
        }
        if (wParam == bannerTimer) {
            if (!bannerUntil_ || GetTickCount64() < bannerUntil_) return 0;
            KillTimer(window_, bannerTimer);
            bannerUntil_ = 0;
            view_.closeBanner();
        }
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
