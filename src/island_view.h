#pragma once

#include "audio_mixer.h"
#include "settings.h"
#include "window_manager.h"

enum class IslandTab { Windows, Audio };
enum class WindowFilter { Minimized, Open };

struct IslandHit {
    enum Kind {
        None, Header, Gear, Tab, Filter, Window, Pin, AutoMinimize, ShowMixer, Quit, Color, Opacity, Size, WindowMode, Language, Volume
    } kind{None};
    int index{-1};

    bool operator==(const IslandHit&) const = default;
};

class IslandView {
public:
    ~IslandView();

    bool setEntries(std::vector<WindowEntry> minimized, std::vector<WindowEntry> open);
    bool setSettings(const IslandSettings& settings);
    bool setLevels(const std::vector<AudioLevel>& levels);
    void setExpanded(bool expanded);
    bool expanded() const { return expanded_; }
    IslandTab tab() const { return tab_; }
    void setTab(IslandTab tab);
    bool settingsOpen() const { return settingsOpen_; }
    void setSettingsOpen(bool open);
    bool showMixer() const { return settings_.showMixer; }
    bool iconsOnly() const { return settings_.windowMode == IslandWindowMode::Icons; }
    const InterfaceText& labels() const { return interfaceText(settings_.language); }
    void setWindowFilter(WindowFilter filter);
    const WindowEntry* entry(int index) const;
    const AudioLevel* level(int index) const;
    int selection() const { return selected_; }
    void moveSelection(int x, int y);
    void scroll(int direction);
    bool setHover(IslandHit hit);
    IslandHit hitTest(POINT point) const;
    int sliderValue(IslandHit hit, POINT point) const;

    bool draw(HWND window, const RECT& workArea, float scale, bool animate);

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
    const std::vector<WindowEntry>& entries() const;
    int rowCount() const;

    std::vector<WindowEntry> minimized_;
    std::vector<WindowEntry> openWindows_;
    std::vector<AudioLevel> levels_;
    std::vector<InteractiveArea> interactive_;
    std::unordered_map<HWND, CachedIcon> icons_;
    IslandSettings settings_;
    IslandTab tab_{IslandTab::Windows};
    WindowFilter filter_{WindowFilter::Minimized};
    bool expanded_{};
    bool settingsOpen_{};
    int firstRow_{};
    int selected_{-1};
    int columns_{1};
    int rowLimit_{6};
    IslandHit hover_;
    float width_{350};
    float height_{46};
    float startWidth_{350};
    float startHeight_{46};
    float targetWidth_{350};
    float targetHeight_{46};
    float scale_{1};
    ULONGLONG animationStart_{};
};
