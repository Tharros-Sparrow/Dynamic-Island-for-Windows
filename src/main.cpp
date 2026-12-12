#include "app_resources.h"
#include "island_panel.h"
#include "telegram_reply.h"
#include "whatsapp_reply.h"
#include "windows_banners.h"
#include "windows_resources.h"

#include <objbase.h>
#include <objidl.h>
#include <roapi.h>
#include <gdiplus.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <windowsx.h>

#include <algorithm>
#include <exception>
#include <iterator>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
#include <utility>

namespace {

constexpr wchar_t controllerClass[] = L"AppHelper.Controller";
constexpr wchar_t instanceMutex[] = L"Local\\AppHelper.WindowIsland";
constexpr UINT updateMessage = WM_APP + 1;
constexpr UINT trayMessage = WM_APP + 2;
constexpr UINT openMessage = WM_APP + 3;
constexpr UINT replyCompletedMessage = WM_APP + 9;
constexpr UINT_PTR refreshTimer = 1;
constexpr UINT_PTR pointerTimer = 2;
constexpr ULONGLONG revealDelay = 170;
constexpr ULONGLONG dismissDelay = 290;
constexpr int hotkeyId = 1;

HWND focusEventSink{};

void CALLBACK onForeground(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) {
    PostMessageW(focusEventSink, updateMessage, 0, 0);
}

struct Display {
    MONITORINFO info;
    std::wstring id;
};

using Displays = std::unordered_map<HMONITOR, Display>;

BOOL CALLBACK readDisplay(HMONITOR monitor, HDC, LPRECT, LPARAM data) {
    auto& displays = *reinterpret_cast<Displays*>(data);
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (GetMonitorInfoW(monitor, reinterpret_cast<MONITORINFO*>(&info))) {
        std::wstring id = info.szDevice;
        // The interface path follows the physical monitor when Windows renumbers DISPLAY names.
        DISPLAY_DEVICEW device{};
        device.cb = sizeof(device);
        for (DWORD index = 0; EnumDisplayDevicesW(info.szDevice, index, &device, EDD_GET_DEVICE_INTERFACE_NAME); ++index) {
            if ((device.StateFlags & DISPLAY_DEVICE_ACTIVE) && *device.DeviceID) {
                id = device.DeviceID;
                break;
            }
        }
        displays.emplace(monitor, Display{{sizeof(MONITORINFO), info.rcMonitor, info.rcWork, info.dwFlags}, std::move(id)});
    }
    return TRUE;
}

POINT cursorPosition() {
    POINT point{};
    GetCursorPos(&point);
    return point;
}

void returnFocus(WindowId window) {
    if (window && identifyWindow(window.handle) == window && IsWindowVisible(window.handle) &&
        !IsIconic(applicationWindow(window.handle))) {
        SetForegroundWindow(window.handle);
    }
}

bool openNotificationSource(HWND owner, const AppNotification& item) {
    if (item.appId.empty() || item.appId.find_first_of(L"\\/:\r\n") != std::wstring::npos) return false;
    const std::wstring target = L"shell:AppsFolder\\" + item.appId;
    PIDLIST_ABSOLUTE path{};
    if (FAILED(SHParseDisplayName(target.c_str(), nullptr, &path, 0, nullptr))) return false;
    SHELLEXECUTEINFOW launch{};
    launch.cbSize = sizeof(launch);
    launch.fMask = SEE_MASK_IDLIST | SEE_MASK_FLAG_NO_UI;
    launch.hwnd = owner;
    launch.lpIDList = path;
    launch.nShow = SW_SHOWNORMAL;
    const bool opened = ShellExecuteExW(&launch) != FALSE;
    CoTaskMemFree(path);
    return opened;
}

std::int64_t notificationClock() {
    FILETIME now{};
    GetSystemTimeAsFileTime(&now);
    return (static_cast<std::int64_t>(now.dwHighDateTime) << 32) | now.dwLowDateTime;
}

const AppNotification* newNotification(const NotificationSnapshot* previous, const NotificationSnapshot& current) {
    if (!previous || previous->status != NotificationStatus::Ready || current.status != NotificationStatus::Ready ||
        current.items.empty()) return nullptr;
    const auto& item = current.items.front();
    if (previous->items.empty()) return &item;
    const auto& last = previous->items.front();
    return item.created > last.created || (item.created == last.created && item.id > last.id) ? &item : nullptr;
}

class App {
public:
    ~App();
    bool start(HINSTANCE instance);

private:
    struct Screen {
        std::unique_ptr<IslandPanel> panel;
        WindowId visibleWindow;
    };

    struct ReplyResult {
        HWND panel;
        NotificationKey key;
        bool sent;
    };

    static LRESULT CALLBACK windowProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT handleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    void syncDisplays();
    void refresh();
    void trackPointer();
    IslandPanel* panelAt(POINT point, bool allowFallback = false) const;
    void openPanel(IslandPanel& panel, bool fromHover = false);
    void closePanel(bool restoreFocus);
    void togglePanel(IslandPanel& panel);
    void restoreWindow(const IslandPanel& panel, int index);
    void refreshMixer(bool force = false);
    std::optional<AppNotification> checkBatteryWarnings(const std::shared_ptr<const std::vector<WirelessBattery>>& levels);
    void dismissNotifications(std::span<const NotificationKey> keys);
    void startNotificationReply(IslandPanel& panel);
    void finishNotificationReply();
    void changeSettings(const IslandSettings& settings);
    void handleCommand(HWND source, IslandCommand action, int index);
    void addTrayIcon();
    void showMenu(POINT point, IslandPanel& panel);
    void shutdown();

    HINSTANCE instance_{};
    HWND host_{};
    HICON icon_{};
    HWND foreground_{};
    HWND foregroundBeforePanel_{};
    HWND hoverCandidate_{};
    HWND suppressedHover_{};
    WindowId lastAppFocus_;
    WindowId returning_;
    ULONGLONG stableAfter_{};
    ULONGLONG returningUntil_{};
    ULONGLONG nextAudioRefresh_{};
    ULONGLONG saveSettingsAt_{};
    ULONGLONG hoverSince_{};
    ULONGLONG outsideSince_{};
    HWINEVENTHOOK focusHook_{};
    UINT taskbarCreated_{};
    bool trayAdded_{};
    bool trayVersion4_{};
    bool panelHadFocus_{};
    bool openedOnHover_{};
    bool menuOpen_{};
    bool waitForFocusAfterRecovery_{};
    bool animate_{true};
    bool stopped_{};
    std::unordered_map<HMONITOR, Screen> screens_;
    Displays displays_;
    IslandPanel* open_{};
    WindowManager windows_;
    IslandSettings settings_{IslandSettings::load()};
    MonitorSettings monitorSettings_{MonitorSettings::load()};
    AudioMixer mixer_;
    MediaPlayer media_;
    WirelessBatteries batteries_;
    NotificationInbox notifications_;
    WindowsBanners windowsBanners_;
    std::shared_ptr<const NotificationSnapshot> notificationSnapshot_;
    std::shared_ptr<const NotificationSnapshot> displayedNotifications_;
    std::shared_ptr<const std::vector<WirelessBattery>> batterySnapshot_;
    std::unordered_map<std::wstring, BatteryCharge> batteryWarningsSent_;
    std::vector<AppNotification> batteryWarnings_;
    std::uint32_t nextBatteryWarningId_{};
    std::int64_t notificationBannerAfter_{};
    std::int64_t quietSince_{notificationClock()};
    std::set<NotificationKey> mutedNotifications_;
    std::mutex replyMutex_;
    std::optional<ReplyResult> replyResult_;
    std::jthread replyWorker_;
};

App::~App() {
    if (host_) {
        DestroyWindow(host_);
    }
}

bool App::start(HINSTANCE instance) {
    windowsBanners_.restore();
    instance_ = instance;
    icon_ = LoadIconW(instance_, MAKEINTRESOURCEW(IDI_ISLAND));
    if (!icon_) icon_ = LoadIconW(nullptr, IDI_APPLICATION);
    WNDCLASSW type{};
    type.lpfnWndProc = windowProcedure;
    type.hInstance = instance;
    type.lpszClassName = controllerClass;
    if (!RegisterClassW(&type) || !IslandPanel::registerClass(instance, icon_)) {
        return false;
    }

    // A hidden top-level window receives taskbar and display broadcasts.
    host_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, controllerClass, nullptr,
                            WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, instance, this);
    if (!host_ || !SetTimer(host_, refreshTimer, 300, nullptr) || !SetTimer(host_, pointerTimer, 40, nullptr)) {
        return false;
    }
    syncDisplays();
    if (screens_.empty()) {
        return false;
    }

    taskbarCreated_ = RegisterWindowMessageW(L"TaskbarCreated");
    addTrayIcon();
    RegisterHotKey(host_, hotkeyId, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_SPACE);
    focusEventSink = host_;
    focusHook_ = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
                                onForeground, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    waitForFocusAfterRecovery_ = windows_.restoreAutomaticallyMinimized();
    if (waitForFocusAfterRecovery_) {
        foreground_ = GetForegroundWindow();
    }
    notifications_.setEnabled(settings_.showNotifications);
    refresh();
    return true;
}

void App::syncDisplays() {
    Displays displays;
    if (!EnumDisplayMonitors(nullptr, nullptr, readDisplay, reinterpret_cast<LPARAM>(&displays)) || displays.empty()) {
        return;
    }

    displays_ = std::move(displays);
    HMONITOR single{};
    if (!monitorSettings_.singleMonitor.empty()) {
        auto selected = std::ranges::find_if(displays_, [&](const auto& entry) {
            return entry.second.id == monitorSettings_.singleMonitor;
        });
        if (selected == displays_.end()) {
            selected = std::ranges::find_if(displays_, [](const auto& entry) {
                return (entry.second.info.dwFlags & MONITORINFOF_PRIMARY) != 0;
            });
        }
        single = (selected == displays_.end() ? displays_.begin() : selected)->first;
    }

    for (const auto& [monitor, display] : displays_) {
        if (single && single != monitor) continue;
        const auto screen = screens_.find(monitor);
        if (screen != screens_.end()) {
            screen->second.panel->setMonitorInfo(monitor, display.info);
            screen->second.panel->setSettings(monitorSettings_.forMonitor(settings_, display.id));
        } else {
            auto panel = std::make_unique<IslandPanel>();
            if (panel->create(instance_, host_, monitor, display.info)) {
                panel->setSettings(monitorSettings_.forMonitor(settings_, display.id));
                screens_.try_emplace(monitor, Screen{std::move(panel), {}});
            }
        }
    }

    for (auto screen = screens_.begin(); screen != screens_.end();) {
        if (displays_.contains(screen->first) && (!single || screen->first == single || !screens_.contains(single))) {
            ++screen;
        } else {
            if (open_ == screen->second.panel.get()) {
                closePanel(true);
            }
            screen = screens_.erase(screen);
        }
    }

    BOOL animation = TRUE;
    if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animation, 0)) {
        animate_ = animation != FALSE;
    }
}

void App::refresh() {
    if (stopped_ || media_.transferringFavoriteFocus()) {
        return;
    }

    finishNotificationReply();
    const auto now = GetTickCount64();
    if (saveSettingsAt_ && now >= saveSettingsAt_) {
        saveSettingsAt_ = settings_.save() && monitorSettings_.save() ? 0 : now + 1500;
    }
    const HWND foreground = GetForegroundWindow();
    const HWND active = applicationWindow(foreground);
    const bool applicationActive = isApplicationWindow(active) && !IsIconic(active);
    if (foreground != foreground_) {
        foreground_ = foreground;
        stableAfter_ = now + 160;
        if (applicationActive) {
            waitForFocusAfterRecovery_ = false;
        }
    }
    if (returning_) {
        if (identifyWindow(returning_.handle) != returning_) {
            returning_ = {};
        } else if (active == returning_.handle && applicationActive) {
            returning_ = {};
            if (open_ && !open_->pinned()) {
                closePanel(false);
            }
        } else if (now >= returningUntil_) {
            returning_ = {};
        }
    }
    if (open_ && !open_->pinned() && !open_->replyOpen() && !menuOpen_ && foreground && foreground != open_->handle() &&
        (panelHadFocus_ || foreground != foregroundBeforePanel_) && (!returning_ || active != returning_.handle)) {
        closePanel(false);
    }

    if (applicationActive) {
        lastAppFocus_ = identifyWindow(foreground);
        const auto screen = screens_.find(MonitorFromWindow(active, MONITOR_DEFAULTTONEAREST));
        if (screen != screens_.end()) {
            screen->second.visibleWindow = identifyWindow(active);
        }
    }

    WindowsByMonitor snapshot;
    for (const auto& [monitor, display] : displays_) {
        const auto screen = screens_.find(monitor);
        snapshot.try_emplace(monitor, MonitorWindows{screen == screens_.end() ? WindowId{} : screen->second.visibleWindow, {}});
    }
    const bool collect = settings_.autoMinimize && !waitForFocusAfterRecovery_ &&
                         (!open_ || (open_->pinned() && applicationActive)) && !menuOpen_ &&
                         !returning_ && now >= stableAfter_;
    windows_.refresh(foreground, snapshot, collect, returning_);
    media_.watchFavorites(open_ && open_->mediaOpen());
    const auto track = media_.track();
    const auto batteryLevels = batteries_.snapshot();
    notifications_.checkPermissionRequest();
    const auto notificationSnapshot = notifications_.snapshot();
    const auto batteryWarning = checkBatteryWarnings(batteryLevels);
    windowsBanners_.update(settings_.quietNotifications ||
        (settings_.showNotifications && notificationSnapshot->status == NotificationStatus::Ready));
    if (settings_.quietNotifications && notificationSnapshot_ != notificationSnapshot) {
        for (const auto& key : notificationSnapshot->keys) {
            if (key.created >= quietSince_) mutedNotifications_.insert(key);
        }
    }
    const bool notificationsChanged = notificationSnapshot_ != notificationSnapshot;
    const auto previous = std::exchange(notificationSnapshot_, notificationSnapshot);
    if (notificationsChanged || !displayedNotifications_) {
        if (batteryWarnings_.empty()) {
            displayedNotifications_ = notificationSnapshot;
        } else {
            auto combined = std::make_shared<NotificationSnapshot>(*notificationSnapshot);
            combined->items.insert(combined->items.end(), batteryWarnings_.begin(), batteryWarnings_.end());
            std::ranges::sort(combined->items, [](const auto& a, const auto& b) {
                return a.created != b.created ? a.created > b.created : a.key() > b.key();
            });
            displayedNotifications_ = std::move(combined);
        }
    }
    if (!monitorSettings_.singleMonitor.empty() && screens_.size() == 1) {
        auto& minimized = snapshot.at(screens_.begin()->first).minimized;
        for (auto& [monitor, display] : snapshot) {
            if (!screens_.contains(monitor)) {
                minimized.insert(minimized.end(), std::make_move_iterator(display.minimized.begin()),
                                 std::make_move_iterator(display.minimized.end()));
            }
        }
    }
    for (auto& [monitor, screen] : screens_) {
        auto& display = snapshot.at(monitor);
        screen.visibleWindow = display.visibleWindow;
        screen.panel->update(std::move(display), animate_, monitorSettings_.forMonitor(settings_, displays_.at(monitor).id));
        screen.panel->setMedia(track);
        screen.panel->setBatteries(batteryLevels);
        screen.panel->setNotifications(displayedNotifications_);
        screen.panel->setMutedCount(mutedNotifications_.size());
    }
    if (batteryWarning || notificationsChanged) {
        const auto* incoming = batteryWarning ? &*batteryWarning : newNotification(previous.get(), *notificationSnapshot);
        if (incoming && incoming->created > notificationBannerAfter_ && !settings_.quietNotifications && !open_ && !menuOpen_) {
            if (auto* panel = panelAt(cursorPosition(), true)) panel->announce(*incoming);
        }
    }
    refreshMixer();
}

std::optional<AppNotification> App::checkBatteryWarnings(const std::shared_ptr<const std::vector<WirelessBattery>>& levels) {
    if (batterySnapshot_ == levels) return std::nullopt;
    batterySnapshot_ = levels;
    std::optional<AppNotification> banner;
    const auto& strings = interfaceText(settings_.language);
    for (const auto& device : *levels) {
        const auto& identity = device.id.empty() ? device.name : device.id;
        const auto charge = batteryCharge(device.percent);
        // A small recovery margin prevents noisy estimates from repeatedly rearming a warning.
        if (device.percent >= 33) {
            batteryWarningsSent_.erase(identity);
            continue;
        }
        auto& warned = batteryWarningsSent_[identity];
        if (device.percent >= 23 && warned == BatteryCharge::Critical) warned = BatteryCharge::Low;
        if (charge <= warned) continue;
        warned = charge;
        const bool critical = charge == BatteryCharge::Critical;
        const auto kind = critical ? NotificationKind::BatteryCritical : NotificationKind::BatteryLow;
        AppNotification warning{++nextBatteryWarningId_, notificationClock(), device.name.empty() ? strings.wirelessDevice : device.name,
                                critical ? strings.batteryCritical : strings.batteryLow,
                                std::wstring(strings.chargeDevice) + L" · " + (device.approximate ? L"≈" : L"") +
                                    std::to_wstring(device.percent) + L"%", {}, kind};
        if (settings_.quietNotifications) mutedNotifications_.insert(warning.key());
        if (!banner || kind > banner->kind) banner = warning;
        if (batteryWarnings_.size() == 32) batteryWarnings_.erase(batteryWarnings_.begin());
        batteryWarnings_.push_back(std::move(warning));
        displayedNotifications_.reset();
    }
    return banner;
}

void App::dismissNotifications(std::span<const NotificationKey> keys) {
    std::vector<NotificationKey> windowsKeys;
    for (const auto& key : keys) {
        if (!key.local) windowsKeys.push_back(key);
    }
    if (!windowsKeys.empty()) notifications_.dismiss(windowsKeys);
    if (std::erase_if(batteryWarnings_, [&](const AppNotification& item) {
            return std::ranges::find(keys, item.key()) != keys.end();
        })) {
        displayedNotifications_.reset();
        refresh();
    }
}

void App::startNotificationReply(IslandPanel& panel) {
    const auto* item = panel.replyNotification();
    if (!item || item->reply == NotificationReply::None) return;
    if (replyWorker_.joinable()) {
        panel.finishReply(false);
        return;
    }

    try {
        replyWorker_ = std::jthread([this, host = host_, window = panel.handle(), selected = *item, draft = panel.replyText()]
                                    (std::stop_token stop) {
            bool sent = false;
            {
                const WinrtApartment apartment;
                if (apartment && !stop.stop_requested()) {
                    const bool cancelable = SUCCEEDED(CoEnableCallCancellation(nullptr));
                    {
                        const std::stop_callback cancel(stop, [threadId = GetCurrentThreadId(), cancelable] {
                            if (cancelable) CoCancelCall(threadId, 0);
                        });
                        try {
                            if (!stop.stop_requested()) {
                                sent = selected.reply == NotificationReply::Telegram ?
                                    telegram_reply::send(selected, notifications_, draft) :
                                    whatsapp_reply::sendDesktop(selected, notifications_, draft);
                            }
                        } catch (const std::exception&) {
                            OutputDebugStringW(L"Dynamic Island: notification reply failed on the worker thread.\n");
                        }
                    }
                    if (cancelable) CoDisableCallCancellation(nullptr);
                }
            }
            if (stop.stop_requested()) return;
            {
                const std::lock_guard lock(replyMutex_);
                replyResult_ = ReplyResult{window, selected.key(), sent};
            }
            PostMessageW(host, replyCompletedMessage, 0, 0);
        });
    } catch (const std::exception&) {
        panel.finishReply(false);
    }
}

void App::finishNotificationReply() {
    if (stopped_ || !replyWorker_.joinable()) return;
    std::optional<ReplyResult> result;
    {
        const std::lock_guard lock(replyMutex_);
        result = std::exchange(replyResult_, std::nullopt);
    }
    if (!result) return;
    replyWorker_.join();
    const auto screen = std::ranges::find_if(screens_, [&](const auto& entry) {
        return entry.second.panel->handle() == result->panel;
    });
    if (screen == screens_.end()) return;
    auto& panel = *screen->second.panel;
    const auto* active = panel.replyNotification();
    if (active && active->key() == result->key) panel.finishReply(result->sent);
}

void App::trackPointer() {
    if (stopped_ || media_.transferringFavoriteFocus() || menuOpen_ || (open_ && open_->draggingControl())) {
        outsideSince_ = 0;
        return;
    }
    if (open_ && (openedOnHover_ || open_->pinned()) && !open_->canRevealOnHover()) {
        closePanel(true);
    }
    if (open_ && (open_->pinned() || open_->settingsOpen() || open_->replyOpen())) {
        outsideSince_ = 0;
        hoverCandidate_ = nullptr;
        return;
    }

    POINT pointer{};
    if (!GetCursorPos(&pointer)) {
        return;
    }
    auto* panel = panelAt(pointer);
    const HWND candidate = panel && panel->canRevealOnHover() && panel->inRevealZone(pointer) ? panel->handle() : nullptr;
    const auto now = GetTickCount64();
    if (candidate != suppressedHover_) {
        suppressedHover_ = nullptr;
    }
    const bool mousePressed = candidate && (GetAsyncKeyState(VK_LBUTTON) < 0 || GetAsyncKeyState(VK_RBUTTON) < 0 ||
                                             GetAsyncKeyState(VK_MBUTTON) < 0);
    if (candidate != hoverCandidate_ || mousePressed) {
        hoverCandidate_ = candidate;
        hoverSince_ = now;
    }

    if (open_ && openedOnHover_) {
        if (open_->containsPointer(pointer)) {
            outsideSince_ = 0;
        } else if (!outsideSince_) {
            outsideSince_ = now;
        } else if (now - outsideSince_ >= dismissDelay) {
            closePanel(true);
        }
    }
    if (candidate && candidate != suppressedHover_ && panel != open_ && now - hoverSince_ >= revealDelay) {
        openPanel(*panel, true);
    }
}

IslandPanel* App::panelAt(POINT point, bool allowFallback) const {
    const auto panel = screens_.find(MonitorFromPoint(point, MONITOR_DEFAULTTONEAREST));
    if (panel != screens_.end()) return panel->second.panel.get();
    return allowFallback && screens_.size() == 1 ? screens_.begin()->second.panel.get() : nullptr;
}

void App::openPanel(IslandPanel& panel, bool fromHover) {
    if (open_ == &panel) {
        return;
    }
    closePanel(fromHover);
    const HWND foreground = GetForegroundWindow();
    if (isApplicationWindow(applicationWindow(foreground))) {
        lastAppFocus_ = identifyWindow(foreground);
    }
    foregroundBeforePanel_ = foreground;
    panelHadFocus_ = foreground == panel.handle();
    openedOnHover_ = fromHover;
    open_ = &panel;
    panel.setExpanded(true);
    if (!fromHover) {
        SetForegroundWindow(panel.handle());
    }
}

void App::closePanel(bool restoreFocus) {
    returning_ = {};
    if (!open_) {
        return;
    }
    auto* panel = open_;
    open_ = nullptr;
    suppressedHover_ = panel->handle();
    foregroundBeforePanel_ = nullptr;
    panelHadFocus_ = false;
    openedOnHover_ = false;
    outsideSince_ = 0;
    if (restoreFocus && GetForegroundWindow() == panel->handle()) {
        returnFocus(lastAppFocus_);
    }
    panel->setExpanded(false);
}

void App::togglePanel(IslandPanel& panel) {
    if (open_ == &panel) {
        closePanel(true);
    } else {
        openPanel(panel);
    }
}

void App::restoreWindow(const IslandPanel& panel, int index) {
    const auto* entry = panel.entry(index);
    if (open_ != &panel || !entry) {
        return;
    }
    const WindowId target = entry->id;
    returning_ = {};
    if (windows_.requestActivation(target)) {
        returning_ = target;
        returningUntil_ = GetTickCount64() + 1000;
    }
    refresh();
}

void App::refreshMixer(bool force) {
    if (!open_ || !open_->mixerOpen() || open_->adjustingVolume()) {
        return;
    }
    const auto now = GetTickCount64();
    if (force || now >= nextAudioRefresh_) {
        mixer_.refresh(settings_.language);
        open_->setLevels(mixer_.levels());
        nextAudioRefresh_ = now + 450;
    }
}

void App::changeSettings(const IslandSettings& settings) {
    if (settings_ != settings) {
        const bool policyChanged = settings_.autoMinimize != settings.autoMinimize;
        if (settings_.showNotifications != settings.showNotifications) {
            notifications_.setEnabled(settings.showNotifications);
        }
        settings_ = settings;
        saveSettingsAt_ = GetTickCount64() + 450;
        for (auto& [monitor, screen] : screens_) {
            screen.panel->setSettings(monitorSettings_.forMonitor(settings_, displays_.at(monitor).id));
        }
        if (policyChanged) {
            if (!settings_.autoMinimize) {
                windows_.restoreAutomaticallyMinimized();
            } else {
                waitForFocusAfterRecovery_ = false;
            }
            refresh();
        }
    }
}

void App::handleCommand(HWND source, IslandCommand action, int index) {
    if (stopped_) {
        return;
    }
    const auto from = std::ranges::find_if(screens_, [source](const auto& entry) {
        return entry.second.panel->handle() == source;
    });
    if (from == screens_.end()) {
        return;
    }
    auto& panel = *from->second.panel;
    switch (action) {
    case IslandCommand::Close:
        if (open_ == &panel) {
            closePanel(true);
        }
        break;
    case IslandCommand::Restore: restoreWindow(panel, index); break;
    case IslandCommand::Pin:
        if (const auto* entry = panel.entry(index)) {
            windows_.togglePin(entry->id);
            refresh();
        }
        break;
    case IslandCommand::Quit: PostMessageW(host_, WM_CLOSE, 0, 0); break;
    case IslandCommand::Menu: showMenu(cursorPosition(), panel); break;
    case IslandCommand::Activate:
        if (open_ == &panel) {
            panelHadFocus_ = true;
        }
        break;
    case IslandCommand::Deactivate:
        PostMessageW(host_, updateMessage, 0, 0);
        break;
    case IslandCommand::TabChanged:
        refreshMixer(true);
        break;
    case IslandCommand::NotificationSettings:
        if (open_ == &panel && panel.notificationsOpen()) {
            ShellExecuteW(panel.handle(), L"open", L"ms-settings:privacy-notifications", nullptr, nullptr, SW_SHOWNORMAL);
        }
        break;
    case IslandCommand::ToggleQuietNotifications: {
        auto settings = settings_;
        settings.quietNotifications = !settings.quietNotifications;
        mutedNotifications_.clear();
        if (settings.quietNotifications) quietSince_ = notificationClock();
        else notificationBannerAfter_ = notificationClock();
        changeSettings(settings);
        for (auto& [monitor, screen] : screens_) screen.panel->setMutedCount(0);
        refresh();
        break;
    }
    case IslandCommand::ClearNotifications:
        if (open_ == &panel && panel.notificationsOpen()) {
            std::vector<NotificationKey> keys;
            for (const auto& item : panel.notificationItems()) keys.push_back(item.key());
            dismissNotifications(keys);
        }
        break;
    case IslandCommand::OpenNotificationApp:
    case IslandCommand::OpenNotificationBanner:
        if (const auto* item = action == IslandCommand::OpenNotificationBanner ? panel.notificationBanner() :
            open_ == &panel && panel.notificationsOpen() ? panel.notification(index) : nullptr) {
            if (openNotificationSource(panel.handle(), *item)) {
                if (action == IslandCommand::OpenNotificationBanner) panel.dismissBanner();
            } else {
                const auto& strings = interfaceText(settings_.language);
                MessageBoxW(panel.handle(), strings.openNotificationFailed, strings.notifications, MB_OK | MB_ICONINFORMATION);
            }
        }
        break;
    case IslandCommand::SendNotificationReply:
        startNotificationReply(panel);
        break;
    case IslandCommand::DismissNotification:
        if (open_ == &panel && panel.notificationsOpen()) {
            if (const auto* item = panel.notification(index)) {
                const std::array keys{item->key()};
                dismissNotifications(keys);
            }
        }
        break;
    case IslandCommand::DismissNotificationBanner:
        if (const auto* item = panel.notificationBanner()) {
            const std::array keys{item->key()};
            dismissNotifications(keys);
            panel.dismissBanner();
        }
        break;
    case IslandCommand::EnableNotifications:
    case IslandCommand::DisableNotifications:
        if (open_ == &panel && panel.notificationsOpen()) {
            auto settings = settings_;
            settings.showNotifications = action == IslandCommand::EnableNotifications;
            changeSettings(settings);
            if (settings.showNotifications) notifications_.requestAccess();
            refresh();
        }
        break;
    case IslandCommand::MediaPrevious:
    case IslandCommand::MediaPlayPause:
    case IslandCommand::MediaNext:
    case IslandCommand::MediaSeek:
        if (open_ == &panel) {
            if (const auto* track = panel.openMediaTrack()) {
                const auto mediaAction = action == IslandCommand::MediaPrevious ? MediaCommand::Previous :
                                         action == IslandCommand::MediaNext ? MediaCommand::Next :
                                         action == IslandCommand::MediaSeek ? MediaCommand::Seek : MediaCommand::PlayPause;
                media_.control(mediaAction, track->revision, index);
            }
        }
        break;
    case IslandCommand::MediaFavorite:
        if (open_ == &panel) {
            if (const auto* track = panel.openMediaTrack(); track && track->service != MediaService::Other &&
                !favoriteBusy(track->favorite)) {
                media_.control(MediaCommand::SetFavorite, track->revision, index, panel.handle());
            }
        }
        break;
    case IslandCommand::Opacity:
    case IslandCommand::Size:
    case IslandCommand::Font:
    case IslandCommand::Theme:
    case IslandCommand::WindowMode:
    case IslandCommand::AutoMinimize:
    case IslandCommand::ShowMixer:
    case IslandCommand::ShowCompact:
    case IslandCommand::Language: {
        auto settings = settings_;
        switch (action) {
        case IslandCommand::Opacity:
            settings.opacity = minimumOpacity + (std::clamp(index, 0, 100) * (100 - minimumOpacity) + 50) / 100;
            break;
        case IslandCommand::Size:
            settings.scalePercent = std::clamp(index, minimumScale, maximumScale);
            break;
        case IslandCommand::Font:
            settings.fontIndex = std::clamp(index, 0, static_cast<int>(islandFonts.size()) - 1);
            break;
        case IslandCommand::Theme:
            settings.selectTheme(index);
            break;
        case IslandCommand::WindowMode:
            settings.windowMode = index == 1 ? IslandWindowMode::Icons : IslandWindowMode::List;
            break;
        case IslandCommand::AutoMinimize:
            settings.autoMinimize = !settings.autoMinimize;
            break;
        case IslandCommand::ShowMixer:
            settings.showMixer = !settings.showMixer;
            break;
        case IslandCommand::ShowCompact:
            settings.showCompact = !settings.showCompact;
            break;
        case IslandCommand::Language:
            settings.language = index == 1 ? Language::English : Language::Russian;
            break;
        default:
            break;
        }
        changeSettings(settings);
        break;
    }
    case IslandCommand::Place: {
        if (index < 0 || index / islandEdgeCount > edgePositionSteps) break;
        const auto& id = displays_.at(from->first).id;
        monitorSettings_.placements.insert_or_assign(id, IslandPlacement{
            static_cast<IslandEdge>(index % islandEdgeCount), index / islandEdgeCount});
        saveSettingsAt_ = GetTickCount64() + 450;
        panel.setSettings(monitorSettings_.forMonitor(settings_, id));
        break;
    }
    case IslandCommand::MonitorMode: {
        const auto id = index == 0 ? displays_.at(from->first).id : std::wstring{};
        if (monitorSettings_.singleMonitor != id) {
            monitorSettings_.singleMonitor = id;
            saveSettingsAt_ = GetTickCount64() + 450;
            PostMessageW(host_, updateMessage, 1, 0);
        }
        break;
    }
    case IslandCommand::Volume:
        if (open_ == &panel && panel.mixerOpen() && panel.adjustingVolume() && mixer_.setVolume(panel.volumeTarget(), index)) {
            panel.setLevels(mixer_.levels());
        }
        break;
    }
}

void App::addTrayIcon() {
    NOTIFYICONDATAW item{};
    item.cbSize = sizeof(item);
    item.hWnd = host_;
    item.uID = 1;
    item.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    item.uCallbackMessage = trayMessage;
    item.hIcon = static_cast<HICON>(LoadImageW(instance_, MAKEINTRESOURCEW(IDI_ISLAND), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));
    if (!item.hIcon) item.hIcon = icon_;
    lstrcpynW(item.szTip, productName, static_cast<int>(std::size(item.szTip)));
    trayAdded_ = Shell_NotifyIconW(NIM_ADD, &item) != FALSE;
    item.uVersion = NOTIFYICON_VERSION_4;
    trayVersion4_ = trayAdded_ && Shell_NotifyIconW(NIM_SETVERSION, &item);
}

void App::showMenu(POINT point, IslandPanel& panel) {
    if (menuOpen_) {
        return;
    }
    HMENU menu = CreatePopupMenu();
    if (!menu) {
        return;
    }
    const auto& labels = interfaceText(settings_.language);
    AppendMenuW(menu, MF_STRING, 1, labels.openIsland);
    AppendMenuW(menu, MF_STRING, 2, labels.settings);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 3, labels.quit);

    const bool temporaryPanel = open_ != &panel;
    if (temporaryPanel) {
        openPanel(panel);
    }
    const HWND owner = panel.handle();
    menuOpen_ = true;
    SetForegroundWindow(owner);
    const UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
                                        point.x, point.y, 0, owner, nullptr);
    DestroyMenu(menu);
    menuOpen_ = false;
    if (IsWindow(owner)) {
        PostMessageW(owner, WM_NULL, 0, 0);
    }
    if (stopped_) {
        return;
    }
    if (command == 3) {
        PostMessageW(host_, WM_CLOSE, 0, 0);
    } else if (command == 1 || command == 2) {
        if (auto* target = panelAt(point, true)) {
            openPanel(*target);
            target->showSettings(command == 2);
        }
    } else if (temporaryPanel && open_ && open_->handle() == owner) {
        closePanel(true);
    }
}

void App::shutdown() {
    stopped_ = true;
    if (saveSettingsAt_) {
        settings_.save();
        monitorSettings_.save();
    }
    focusEventSink = nullptr;
    if (focusHook_) {
        UnhookWinEvent(focusHook_);
    }
    KillTimer(host_, refreshTimer);
    KillTimer(host_, pointerTimer);
    UnregisterHotKey(host_, hotkeyId);
    if (trayAdded_) {
        NOTIFYICONDATAW item{};
        item.cbSize = sizeof(item);
        item.hWnd = host_;
        item.uID = 1;
        Shell_NotifyIconW(NIM_DELETE, &item);
    }
    windows_.restoreAll();
    windowsBanners_.restore();
    replyWorker_.request_stop();
    open_ = nullptr;
    screens_.clear();
}

LRESULT CALLBACK App::windowProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        app = static_cast<App*>(create->lpCreateParams);
        app->host_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
    }
    return app ? app->handleMessage(window, message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
}

LRESULT App::handleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == taskbarCreated_ && taskbarCreated_) {
        addTrayIcon();
        windows_.taskbarRecreated();
        PostMessageW(host_, updateMessage, 0, 0);
        return 0;
    }
    switch (message) {
    case replyCompletedMessage:
        finishNotificationReply();
        return 0;
    case islandCommandMessage:
        handleCommand(reinterpret_cast<HWND>(lParam), static_cast<IslandCommand>(LOWORD(wParam)), HIWORD(wParam));
        return 0;
    case islandColorMessage: {
        if (stopped_ || !open_ || open_->handle() != reinterpret_cast<HWND>(lParam)) {
            return 0;
        }
        auto settings = settings_;
        const auto detail = open_->settingsDetail();
        if (detail == IslandSettingsDetail::TextColor && (wParam <= 0xffffff || wParam == CLR_INVALID)) {
            settings.setForeground(static_cast<COLORREF>(wParam));
        } else if (detail == IslandSettingsDetail::BackgroundColor && wParam <= 0xffffff) {
            settings.setBackground(static_cast<COLORREF>(wParam));
        }
        changeSettings(settings);
        return 0;
    }
    case trayMessage: {
        const UINT event = LOWORD(lParam);
        POINT point = trayVersion4_ ? POINT{GET_X_LPARAM(wParam), GET_Y_LPARAM(wParam)} : cursorPosition();
        if (point.x == -1 && point.y == -1) {
            point = cursorPosition();
        }
        if (auto* panel = panelAt(point, true)) {
            if (event == NIN_SELECT || event == NIN_KEYSELECT || (!trayVersion4_ && event == WM_LBUTTONUP)) {
                togglePanel(*panel);
            } else if (event == WM_CONTEXTMENU || (!trayVersion4_ && event == WM_RBUTTONUP)) {
                showMenu(point, *panel);
            }
        }
        return 0;
    }
    case openMessage:
        if (auto* panel = panelAt(cursorPosition(), true)) {
            openPanel(*panel);
        }
        return 0;
    case WM_HOTKEY:
        if (wParam == hotkeyId && !menuOpen_) {
            if (auto* panel = panelAt(cursorPosition(), true)) {
                togglePanel(*panel);
            }
        }
        return 0;
    case WM_DEVICECHANGE:
        batteries_.refresh();
        [[fallthrough]];
    case WM_DISPLAYCHANGE:
    case WM_SETTINGCHANGE:
        PostMessageW(host_, updateMessage, 1, 0);
        return 0;
    case WM_TIMER:
        if (wParam == refreshTimer) {
            refresh();
        } else if (wParam == pointerTimer) {
            trackPointer();
        }
        return 0;
    case updateMessage:
        if (wParam == 1) {
            syncDisplays();
        }
        refresh();
        return 0;
    case WM_DESTROY:
        shutdown();
        PostQuitMessage(0);
        return 0;
    case WM_ENDSESSION:
        if (wParam) {
            stopped_ = true;
            windowsBanners_.restore();
        }
        return 0;
    case WM_NCDESTROY:
        host_ = nullptr;
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

int run(HINSTANCE instance) {
    App app;
    if (!app.start(instance)) {
        MessageBoxW(nullptr, interfaceText(IslandSettings::load().language).createWindowError, productName, MB_OK | MB_ICONERROR);
        return 1;
    }

    MSG message{};
    BOOL status;
    while ((status = GetMessageW(&message, nullptr, 0, 0)) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return status == 0 ? static_cast<int>(message.wParam) : 1;
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    const HANDLE singleInstance = CreateMutexW(nullptr, FALSE, instanceMutex);
    const DWORD mutexError = GetLastError();
    if (!singleInstance) {
        MessageBoxW(nullptr, interfaceText(IslandSettings::load().language).launchError, productName, MB_OK | MB_ICONERROR);
        return 1;
    }
    if (mutexError == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(controllerClass, nullptr);
        if (!existing) {
            existing = FindWindowW(L"AppHelper.WindowIsland", nullptr);
        }
        if (existing) {
            PostMessageW(existing, openMessage, 0, 0);
        }
        CloseHandle(singleInstance);
        return 0;
    }

    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR gdiplus{};
    if (Gdiplus::GdiplusStartup(&gdiplus, &input, nullptr) != Gdiplus::Ok) {
        CloseHandle(singleInstance);
        MessageBoxW(nullptr, interfaceText(IslandSettings::load().language).drawingError, productName, MB_OK | MB_ICONERROR);
        return 1;
    }

    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    const HRESULT winrt = RoInitialize(RO_INIT_SINGLETHREADED);
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_WIN95_CLASSES};
    InitCommonControlsEx(&controls);
    const int result = run(instance);
    if (SUCCEEDED(winrt)) {
        RoUninitialize();
    }
    if (SUCCEEDED(com)) {
        CoUninitialize();
    }
    Gdiplus::GdiplusShutdown(gdiplus);
    CloseHandle(singleInstance);
    return result;
}
