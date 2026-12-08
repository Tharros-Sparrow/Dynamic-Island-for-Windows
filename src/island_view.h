#pragma once

#include "audio_mixer.h"
#include "media_player.h"
#include "notification_inbox.h"
#include "notification_reply.h"
#include "settings.h"
#include "window_manager.h"
#include "wireless_batteries.h"

#include <array>
#include <memory>
#include <optional>
#include <string_view>
#include <type_traits>

namespace Gdiplus { class Bitmap; }

enum class IslandTab { Windows, Audio, Media, Notifications };
enum class IslandSettingsPage { Layout, Appearance, General };
enum class IslandSettingsDetail { Overview, BackgroundColor, TextColor, Themes, Fonts, Language, AppDisplay };

inline constexpr std::array islandSwatches{
    defaultIslandColor, RGB(41, 47, 60), RGB(77, 89, 107), RGB(166, 178, 195), RGB(231, 234, 241), RGB(255, 255, 255),
    RGB(222, 84, 105), RGB(230, 135, 80), RGB(221, 175, 74), RGB(66, 167, 130), RGB(63, 135, 214), RGB(138, 108, 214)
};

struct IslandSliderTrack {
    float left;
    float right;
};

struct IslandHit {
    enum Kind {
        None, Expand, Collapse, Gear, PanelPin, Tab, Window, Pin, AutoMinimize, ShowMixer, ShowCompact, HideWindowsBanners,
        Quit, SettingsPage, SettingsDetail, MoveIsland, ResizeIsland, Opacity, Font, Theme, Swatch, ColorChannel,
        AutomaticTextColor, WindowMode, Language, Volume, MediaPrevious, MediaPlayPause, MediaNext, MediaSeek, MediaFavorite,
        NotificationTab, NotificationBanner, EnableNotifications, DisableNotifications, NotificationSettings,
        NotificationRow, ClearNotifications, DismissNotification, DismissNotificationBanner, Battery, BatteryOverflow,
        ReplyNotification, ReplyNotificationBanner, ReplyInput, SendReply, CancelReply
    } kind{None};
    int index{-1};

    bool operator==(const IslandHit&) const = default;
};

class IslandView {
public:
    IslandView();
    ~IslandView();

    bool setEntries(std::vector<WindowEntry> minimized);
    std::size_t minimizedCount() const { return minimized_.size(); }
    bool setSettings(const IslandSettings& settings);
    bool setLevels(const std::vector<AudioLevel>& levels);
    bool setMedia(std::shared_ptr<const MediaTrack> track);
    bool setBatteries(std::shared_ptr<const std::vector<WirelessBattery>> batteries);
    std::wstring batteryHint(int index) const;
    const MediaTrack* media() const { return media_.get(); }
    std::wstring_view mediaFavoriteHint() const;
    bool setNotifications(std::shared_ptr<const NotificationSnapshot> snapshot);
    bool setMutedCount(std::size_t count);
    std::wstring notificationBellHint() const;
    std::size_t notificationCount() const { return notifications_ ? notifications_->items.size() : 0; }
    const AppNotification* notification(int index) const;
    std::span<const AppNotification> notificationItems() const;
    const AppNotification* replyNotification() const;
    void setReply(std::optional<NotificationKey> key);
    void setReplyReady(bool ready) { replyReady_ = ready; }
    void setReplyError(bool error) { replyError_ = error; }
    bool replyError() const { return replyError_; }
    bool canShowBanner(const AppNotification& item) const {
        return (settings_.showNotifications || item.isLocal()) && !settings_.quietNotifications && !expanded_;
    }
    bool canKeepBanner() const { return banner_ && canShowBanner(*banner_); }
    bool hasBanner() const { return banner_.has_value(); }
    const AppNotification* banner() const { return banner_ && bannerOpen_ ? &*banner_ : nullptr; }
    void showBanner(const AppNotification& item) { banner_ = item; bannerOpen_ = true; }
    void closeBanner() { bannerOpen_ = false; }
    void clearBanner() { closeBanner(); banner_.reset(); }
    void setMediaSeekPreview(std::optional<int> value) { mediaSeekPreview_ = value; }
    void setExpanded(bool expanded);
    bool expanded() const { return expanded_; }
    void setPinned(bool pinned) { pinned_ = pinned; }
    bool pinned() const { return pinned_; }
    IslandTab tab() const { return tab_; }
    std::wstring_view tabLabel(IslandTab tab) const;
    void setTab(IslandTab tab);
    bool settingsOpen() const { return settingsOpen_; }
    void setSettingsOpen(bool open);
    void setSettingsPage(IslandSettingsPage page);
    void setSettingsDetail(IslandSettingsDetail detail);
    IslandSettingsDetail settingsDetail() const { return settingsDetail_; }
    COLORREF paletteColor() const;
    std::array<COLORREF, islandSwatches.size()> swatches() const;
    POINT position(const RECT& area, SIZE size) const;
    float renderedScale() const { return scale_; }
    float horizontalAnchor() const { return geometryInitialized_ ? anchorMotion_.value : settings_.horizontalAnchor(); }
    float verticalAnchor() const { return geometryInitialized_ ? verticalMotion_.value : settings_.verticalAnchor(); }
    void setMovePreview(std::optional<POINT> origin);
    void setResizePreview(std::optional<int> percent) { resizePreview_ = percent; }
    IslandEdge edge() const { return settings_.edge; }
    IslandEdge dropEdge() const { return previewEdge_.value_or(edge()); }
    bool showMixer() const { return settings_.showMixer; }
    bool showCompact() const { return settings_.showCompact; }
    bool iconsOnly() const { return settings_.windowMode == IslandWindowMode::Icons; }
    const InterfaceText& labels() const { return interfaceText(settings_.language); }
    const WindowEntry* entry(int index) const;
    const AudioLevel* level(int index) const;
    int selection() const { return selected_; }
    void moveSelection(int x, int y);
    void scroll(int direction);
    bool setHover(IslandHit hit);
    IslandHit hitTest(POINT point) const;
    std::optional<IslandSliderTrack> sliderTrack(IslandHit hit) const;

    bool draw(HWND window, const RECT& workArea, float scale, bool animate, NotificationReplyEditor* replyEditor = nullptr);
    void resetAnimation();

private:
    struct Spring {
        float value{};
        float velocity{};

        void settle(float target);
        bool advance(float target, float seconds, float frequency, float tolerance);
        void constrain(float minimum, float maximum);
    };

    struct InteractiveArea {
        IslandHit hit;
        float x{}, y{}, width{}, height{};
    };

    struct DestroyCachedIcon {
        void operator()(HICON icon) const noexcept { DestroyIcon(icon); }
    };

    struct CachedIcon {
        WindowId id;
        std::unique_ptr<std::remove_pointer_t<HICON>, DestroyCachedIcon> icon;
        UINT dpi{};
        int pixels{};
    };

    struct FramePlacement;

    HICON icon(const WindowId& id, UINT dpi, int pixels);
    int rowCount() const;
    float panelWidthForContent() const;
    float settingsBodyHeight() const;
    bool animateFrame(float targetWidth, float targetHeight, float targetScale, float workWidth, float workHeight, bool animate);
    bool animateContour(POINT origin, SIZE size, bool animate);
    FramePlacement placeFrame(const RECT& area, SIZE size);

    static constexpr float compactWidth = 152;
    static constexpr float compactHeight = 34;

    std::vector<WindowEntry> minimized_;
    std::vector<AudioLevel> levels_;
    std::shared_ptr<const MediaTrack> media_;
    std::shared_ptr<const std::vector<WirelessBattery>> batteries_;
    std::shared_ptr<const NotificationSnapshot> notifications_;
    std::optional<AppNotification> banner_;
    std::optional<NotificationKey> replyKey_;
    bool replyReady_{};
    bool replyError_{};
    std::size_t mutedCount_{};
    std::shared_ptr<const std::vector<std::uint8_t>> coverBytes_;
    std::unique_ptr<Gdiplus::Bitmap> coverBitmap_;
    std::optional<int> mediaSeekPreview_;
    std::vector<InteractiveArea> interactive_;
    std::unordered_map<HWND, CachedIcon> icons_;
    IslandSettings settings_;
    IslandTab tab_{IslandTab::Windows};
    IslandSettingsPage settingsPage_{IslandSettingsPage::Layout};
    IslandSettingsDetail settingsDetail_{IslandSettingsDetail::Overview};
    bool expanded_{};
    bool pinned_{};
    bool settingsOpen_{};
    bool bannerOpen_{};
    int firstRow_{};
    int selected_{-1};
    int columns_{1};
    int rowLimit_{6};
    IslandHit hover_;
    float width_{compactWidth};
    float height_{compactHeight};
    float scale_{1};
    Spring widthMotion_{compactWidth};
    Spring heightMotion_{compactHeight};
    Spring scaleMotion_{1};
    Spring anchorMotion_{0.5f};
    Spring verticalMotion_;
    Spring contourMotion_;
    std::optional<POINT> movePreview_;
    std::optional<IslandEdge> previewEdge_;
    std::optional<int> resizePreview_;
    POINT previousOrigin_{};
    SIZE previousSize_{};
    ULONGLONG previousContourFrame_{};
    bool geometryInitialized_{};
    ULONGLONG lastAnimationFrame_{};
};
