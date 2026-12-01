#pragma once

#include "audio_mixer.h"
#include "media_player.h"
#include "settings.h"
#include "window_manager.h"

#include <array>
#include <optional>

namespace Gdiplus { class Bitmap; }

enum class IslandTab { Windows, Audio, Media };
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
        None, Expand, Collapse, Gear, PanelPin, Tab, Window, Pin, AutoMinimize, ShowMixer, ShowCompact,
        Quit, SettingsPage, SettingsDetail, Edge, Alignment, Size, SizePreset, Opacity, Font, Theme, Swatch, ColorChannel,
        AutomaticTextColor, WindowMode, Language, Volume, MediaPrevious, MediaPlayPause, MediaNext, MediaSeek
    } kind{None};
    int index{-1};

    bool operator==(const IslandHit&) const = default;
};

class IslandView {
public:
    ~IslandView();

    bool setEntries(std::vector<WindowEntry> minimized);
    std::size_t minimizedCount() const { return minimized_.size(); }
    bool setSettings(const IslandSettings& settings);
    bool setLevels(const std::vector<AudioLevel>& levels);
    bool setMedia(std::shared_ptr<const MediaTrack> track);
    const MediaTrack* media() const { return media_.get(); }
    void setMediaSeekPreview(std::optional<int> value) { mediaSeekPreview_ = value; }
    void setExpanded(bool expanded);
    bool expanded() const { return expanded_; }
    void setPinned(bool pinned) { pinned_ = pinned; }
    bool pinned() const { return pinned_; }
    IslandTab tab() const { return tab_; }
    void setTab(IslandTab tab);
    bool settingsOpen() const { return settingsOpen_; }
    void setSettingsOpen(bool open);
    void setSettingsPage(IslandSettingsPage page);
    void setSettingsDetail(IslandSettingsDetail detail);
    IslandSettingsDetail settingsDetail() const { return settingsDetail_; }
    COLORREF paletteColor() const;
    std::array<COLORREF, islandSwatches.size()> swatches() const;
    POINT position(const RECT& area, SIZE size) const { return settings_.position(area, size); }
    bool atBottom() const { return settings_.edge == IslandEdge::Bottom; }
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

    bool draw(HWND window, const RECT& workArea, float scale, bool animate);
    void resetAnimation();

private:
    struct InteractiveArea {
        IslandHit hit;
        float x{}, y{}, width{}, height{};
    };

    struct CachedIcon {
        WindowId id;
        HICON icon{};
        UINT dpi{};
        int pixels{};
    };

    HICON icon(const WindowId& id, UINT dpi, int pixels);
    int rowCount() const;
    float settingsBodyHeight() const;

    static constexpr float compactWidth = 144;
    static constexpr float compactHeight = 34;

    std::vector<WindowEntry> minimized_;
    std::vector<AudioLevel> levels_;
    std::shared_ptr<const MediaTrack> media_;
    std::shared_ptr<const std::vector<std::uint8_t>> coverBytes_;
    std::shared_ptr<Gdiplus::Bitmap> coverBitmap_;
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
    int firstRow_{};
    int selected_{-1};
    int columns_{1};
    int rowLimit_{6};
    IslandHit hover_;
    float width_{compactWidth};
    float height_{compactHeight};
    float startWidth_{compactWidth};
    float startHeight_{compactHeight};
    float targetWidth_{compactWidth};
    float targetHeight_{compactHeight};
    float scale_{1};
    ULONGLONG animationStart_{};
};
