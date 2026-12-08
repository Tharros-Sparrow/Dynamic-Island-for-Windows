#pragma once

#include "island_view.h"

constexpr UINT islandCommandMessage = WM_APP + 4;
constexpr UINT islandColorMessage = WM_APP + 5;

enum class IslandCommand : WORD {
    Close, Restore, Pin, AutoMinimize, ShowMixer, ShowCompact, Quit, Menu, Activate, Deactivate, TabChanged,
    Opacity, Size, Place, Font, Theme, WindowMode, Language, Volume,
    MediaPrevious, MediaPlayPause, MediaNext, MediaSeek, MediaFavorite, EnableNotifications, DisableNotifications, NotificationSettings,
    ToggleQuietNotifications, ClearNotifications, DismissNotification, OpenNotificationApp, OpenNotificationBanner,
    DismissNotificationBanner, HideWindowsBanners, SendNotificationReply
};

class IslandPanel {
public:
    static bool registerClass(HINSTANCE instance, HICON icon);
    bool create(HINSTANCE instance, HWND controller, HMONITOR monitor, const MONITORINFO& info);
    ~IslandPanel();

    HWND handle() const { return window_; }
    bool pinned() const { return view_.pinned(); }
    bool settingsOpen() const { return view_.settingsOpen(); }
    IslandSettingsDetail settingsDetail() const { return view_.settingsDetail(); }
    const WindowEntry* entry(int index) const { return view_.entry(index); }
    const AppNotification* notification(int index) const { return view_.notification(index); }
    const AppNotification* notificationBanner() const { return view_.banner(); }
    const AppNotification* replyNotification() const { return view_.replyNotification(); }
    std::wstring replyText() const { return replyEditor_.text(); }
    bool replyOpen() const { return replyEditor_.handle() != nullptr; }
    void finishReply(bool sent);
    std::span<const AppNotification> notificationItems() const { return view_.notificationItems(); }
    bool mixerOpen() const { return view_.expanded() && !view_.settingsOpen() && view_.tab() == IslandTab::Audio; }
    bool notificationsOpen() const { return view_.expanded() && !view_.settingsOpen() && view_.tab() == IslandTab::Notifications; }
    bool mediaOpen() const { return view_.expanded() && !view_.settingsOpen() && view_.tab() == IslandTab::Media; }
    const MediaTrack* openMediaTrack() const {
        return mediaOpen() ? view_.media() : nullptr;
    }
    bool adjustingVolume() const { return drag_.kind == IslandHit::Volume; }
    bool draggingControl() const { return drag_.kind != IslandHit::None || layoutDrag_.has_value(); }
    bool canRevealOnHover() const { return !fullScreen_ && (view_.expanded() || !replyOpen()); }
    bool inRevealZone(POINT point) const;
    bool containsPointer(POINT point) const;
    std::wstring_view volumeTarget() const { return volumeTarget_; }
    void setMonitorInfo(HMONITOR monitor, const MONITORINFO& info);
    void update(MonitorWindows windows, bool animate, const IslandSettings& settings);
    void setSettings(const IslandSettings& settings);
    void setLevels(const std::vector<AudioLevel>& levels);
    void setMedia(std::shared_ptr<const MediaTrack> track);
    void setBatteries(std::shared_ptr<const std::vector<WirelessBattery>> batteries);
    void setNotifications(std::shared_ptr<const NotificationSnapshot> snapshot);
    void setMutedCount(std::size_t count);
    void dismissBanner();
    void announce(const AppNotification& item);
    void setExpanded(bool expanded);
    void showSettings(bool open);

private:
    struct LayoutDrag {
        IslandHit action;
        POINT start;
        RECT frame;
        float startScale{};
        float percentPerPixel{};
        int scalePercent{};
        bool moved{};
    };

    static LRESULT CALLBACK windowProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT handleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    void movePointer(HWND window, POINT point, WPARAM buttons);
    void showHoverTip(POINT point);
    void releasePointer(POINT point);
    RECT edgeZone() const;
    void render();
    void clearBanner();
    void command(IslandCommand action, int value = 0) const;
    void applyColor(COLORREF color) const;
    void changeTab(IslandTab tab);
    void scheduleTabHover(IslandHit hit);
    void cancelTabHover();
    void applyTabHover(POINT point);
    void beginLayoutDrag(IslandHit hit, POINT point);
    void moveLayoutDrag(POINT point);
    void endLayoutDrag(bool commit, bool releaseCapture = true);
    void beginSliderDrag(IslandHit hit, POINT point);
    void moveSlider(POINT point);
    void endSliderDrag(bool releaseCapture = true);
    void showTooltip(std::wstring_view label, POINT position);
    void hideTooltip();
    void startReply(const AppNotification& item);
    void closeReply();
    void submitReply();

    HWND window_{};
    HWND controller_{};
    HWND tooltip_{};
    std::wstring tooltipText_;
    std::wstring volumeTarget_;
    IslandHit drag_;
    std::optional<LayoutDrag> layoutDrag_;
    IslandHit::Kind pressedNotificationAction_{IslandHit::None};
    std::uint64_t pressedFavoriteRevision_{};
    bool saveFavorite_{};
    std::optional<NotificationKey> pressedNotification_;
    IslandSliderTrack dragTrack_{};
    int dragValue_{-1};
    ULONGLONG bannerUntil_{};
    IslandHit hoverTab_;
    ULONGLONG tabHoverAt_{};
    ULONGLONG bellClickUntil_{};
    RECT workArea_{};
    RECT monitorArea_{};
    bool layoutChanged_{true};
    bool fullScreen_{};
    bool mouseTracking_{};
    bool animating_{};
    bool animate_{true};
    bool replySending_{};
    NotificationReplyEditor replyEditor_;
    IslandView view_;
};
