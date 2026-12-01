#include "island_view.h"

#include <objidl.h>
#include <gdiplus.h>
#include <commctrl.h>
#include <commoncontrols.h>
#include <shellapi.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <numbers>
#include <string_view>

namespace {

using namespace Gdiplus;

constexpr float panelWidth = 610;
constexpr float headerHeight = 46;
constexpr float bodyTop = 52;
constexpr float panelPadding = 18;
constexpr float settingsFooter = 43;
constexpr float listRowHeight = 52;
constexpr float iconRowHeight = 63;
constexpr float audioRowHeight = 55;
constexpr float settingsHeight = 321;
constexpr float emptyHeight = 67;
constexpr std::array languageNames{L"Русский", L"English"};

struct Box {
    float x, y, width, height;
    RectF rect() const { return {x, y, width, height}; }
    float right() const { return x + width; }
    float bottom() const { return y + height; }
};

Color mix(Color a, Color b, float amount) {
    const auto channel = [amount](BYTE first, BYTE second) { return static_cast<BYTE>(std::lerp(first, second, amount)); };
    return {255, channel(a.GetRed(), b.GetRed()), channel(a.GetGreen(), b.GetGreen()), channel(a.GetBlue(), b.GetBlue())};
}

Color fromColorRef(COLORREF value) {
    return {255, GetRValue(value), GetGValue(value), GetBValue(value)};
}

std::wstring colorHex(COLORREF value) {
    wchar_t hex[8]{};
    swprintf(hex, std::size(hex), L"#%02X%02X%02X", static_cast<unsigned>(GetRValue(value)),
             static_cast<unsigned>(GetGValue(value)), static_cast<unsigned>(GetBValue(value)));
    return hex;
}

struct Palette {
    Color base;
    Color surface;
    Color ink;
    Color secondary;
    Color accent;
    Color amber;
    Color tile;
    Color hover;
    Color border;

    explicit Palette(const IslandSettings& settings) {
        const COLORREF background = settings.background();
        const auto* preset = settings.theme();
        const BYTE red = GetRValue(background), green = GetGValue(background), blue = GetBValue(background);
        const bool light = 0.299 * red + 0.587 * green + 0.114 * blue >= 145;
        base = Color(255, red, green, blue);
        surface = Color(static_cast<BYTE>(settings.opacity * 255 / 100), red, green, blue);
        ink = light ? Color(255, 21, 23, 27) : Color(255, 247, 247, 249);
        if (preset && settings.themeBackground == CLR_INVALID) {
            ink = fromColorRef(preset->foreground);
        }
        secondary = mix(base, ink, 0.71f);
        accent = preset ? fromColorRef(preset->accent) : light ? Color(255, 31, 65, 117) : Color(255, 189, 216, 252);
        amber = preset ? fromColorRef(preset->extraColors ? (*preset->extraColors)[2] : preset->accent) :
                light ? Color(255, 91, 45, 0) : Color(255, 255, 207, 136);
        tile = mix(base, ink, 0.08f);
        hover = mix(base, ink, 0.15f);
        border = mix(base, ink, 0.25f);
    }
};

void roundedPath(GraphicsPath& path, Box box, float radius) {
    const float diameter = radius * 2;
    const float right = box.x + box.width;
    const float bottom = box.y + box.height;
    path.AddArc(box.x, box.y, diameter, diameter, 180, 90);
    path.AddArc(right - diameter, box.y, diameter, diameter, 270, 90);
    path.AddArc(right - diameter, bottom - diameter, diameter, diameter, 0, 90);
    path.AddArc(box.x, bottom - diameter, diameter, diameter, 90, 90);
    path.CloseFigure();
}

void islandPath(GraphicsPath& path, float width, float height) {
    const float edge = 0.5f;
    const float shoulder = std::min({22.0f, width / 9, height / 3});
    const float left = edge + shoulder;
    const float right = width - left;
    const float bottom = height - edge;
    const float radius = std::min({34.0f, (right - left) / 2, bottom - shoulder - edge});
    path.AddLine(edge, edge, width - edge, edge);
    path.AddBezier(width - edge, edge, right + shoulder * 0.32f, edge, right, shoulder * 0.45f, right, shoulder + edge);
    path.AddLine(right, shoulder + edge, right, bottom - radius);
    path.AddArc(right - 2 * radius, bottom - 2 * radius, 2 * radius, 2 * radius, 0, 90);
    path.AddArc(left, bottom - 2 * radius, 2 * radius, 2 * radius, 90, 90);
    path.AddLine(left, bottom - radius, left, shoulder + edge);
    path.AddBezier(left, shoulder + edge, left, shoulder * 0.45f, left - shoulder * 0.32f, edge, edge, edge);
    path.CloseFigure();
}

void fill(Graphics& graphics, Box box, float radius, Color color) {
    if (box.width <= 0 || box.height <= 0) {
        return;
    }
    SolidBrush brush(color);
    if (radius > 0) {
        GraphicsPath path;
        roundedPath(path, box, std::min({radius, box.width / 2, box.height / 2}));
        graphics.FillPath(&brush, &path);
    } else {
        graphics.FillRectangle(&brush, box.rect());
    }
}

void text(Graphics& graphics, const FontFamily& family, std::wstring_view value, Box box, Color color, float size,
          INT weight, StringAlignment align, bool translucent) {
    if (box.width <= 0 || value.empty()) {
        return;
    }
    Font font(&family, size, weight, UnitPixel);
    StringFormat format;
    format.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsLineLimit);
    format.SetTrimming(StringTrimmingEllipsisCharacter);
    format.SetLineAlignment(StringAlignmentCenter);
    format.SetAlignment(align);
    if (translucent) {
        const bool bright = (color.GetRed() + color.GetGreen() + color.GetBlue()) / 3 > 130;
        const BYTE contrast = bright ? 0 : 255;
        SolidBrush shadow(Color(180, contrast, contrast, contrast));
        RectF offset = box.rect();
        offset.Offset(0.4f, 0.8f);
        graphics.DrawString(value.data(), static_cast<INT>(value.size()), &font, offset, &format, &shadow);
    }
    SolidBrush brush(color);
    graphics.DrawString(value.data(), static_cast<INT>(value.size()), &font, box.rect(), &format, &brush);
}

void stackGlyph(Graphics& graphics, float x, float y, Color color) {
    Pen pen(color, 1.5f);
    pen.SetLineJoin(LineJoinRound);
    GraphicsPath path;
    roundedPath(path, {x, y + 4, 13, 10}, 2);
    graphics.DrawPath(&pen, &path);
    const PointF back[]{{x + 4, y + 1}, {x + 15, y + 1}, {x + 17, y + 3}, {x + 17, y + 10}};
    graphics.DrawLines(&pen, back, static_cast<INT>(std::size(back)));
}

void speakerGlyph(Graphics& graphics, float x, float y, Color color) {
    const PointF speaker[]{{x, y + 5}, {x + 3, y + 5}, {x + 7, y + 2}, {x + 7, y + 13},
                           {x + 3, y + 10}, {x, y + 10}};
    SolidBrush brush(color);
    graphics.FillPolygon(&brush, speaker, static_cast<INT>(std::size(speaker)));
    Pen wave(color, 1.25f);
    graphics.DrawArc(&wave, x + 6, y + 3, 8.0f, 9.0f, -61, 122);
}

void musicGlyph(Graphics& graphics, float x, float y, float scale, Color color) {
    Pen pen(color, 1.65f * scale);
    pen.SetLineJoin(LineJoinRound);
    const PointF stem[]{{x + 5 * scale, y + 11 * scale}, {x + 5 * scale, y - 10 * scale},
                        {x + 12 * scale, y - 7 * scale}, {x + 12 * scale, y - 4 * scale}};
    graphics.DrawLines(&pen, stem, static_cast<INT>(std::size(stem)));
    SolidBrush brush(color);
    graphics.FillEllipse(&brush, x - 5 * scale, y + 5 * scale, 11 * scale, 7 * scale);
}

void transportGlyph(Graphics& graphics, float x, float y, IslandHit::Kind action, bool playing, Color color) {
    if (action == IslandHit::MediaPlayPause && playing) {
        fill(graphics, {x - 6, y - 8, 4, 16}, 1.3f, color);
        fill(graphics, {x + 2, y - 8, 4, 16}, 1.3f, color);
        return;
    }
    const float direction = action == IslandHit::MediaPrevious ? -1.0f : 1.0f;
    const bool skip = action != IslandHit::MediaPlayPause;
    if (skip) {
        fill(graphics, {x + direction * 7 - 1.5f, y - 6.5f, 3, 13}, 1.1f, color);
        x -= direction * 2;
    } else {
        x += 2;
    }
    const float halfHeight = skip ? 6.0f : 8.0f;
    const PointF points[]{{x - direction * 5, y - halfHeight}, {x + direction * 6, y},
                          {x - direction * 5, y + halfHeight}};
    SolidBrush brush(color);
    graphics.FillPolygon(&brush, points, static_cast<INT>(std::size(points)));
}

std::wstring mediaTime(std::int64_t milliseconds) {
    const auto seconds = milliseconds / 1000;
    const auto minutes = seconds / 60;
    wchar_t result[32]{};
    if (minutes >= 60) {
        swprintf(result, std::size(result), L"%lld:%02lld:%02lld", minutes / 60, minutes % 60, seconds % 60);
    } else {
        swprintf(result, std::size(result), L"%lld:%02lld", minutes, seconds % 60);
    }
    return result;
}

std::shared_ptr<Bitmap> decodeCover(const std::vector<std::uint8_t>& bytes) {
    if (bytes.empty()) return {};
    IStream* raw{};
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &raw))) return {};
    const auto release = [](IStream* stream) { stream->Release(); };
    const std::unique_ptr<IStream, decltype(release)> stream(raw, release);
    ULONG written{};
    const auto size = static_cast<ULONG>(bytes.size());
    if (FAILED(stream->Write(bytes.data(), size, &written)) || written != size ||
        FAILED(stream->Seek({}, STREAM_SEEK_SET, nullptr))) return {};

    Bitmap source(stream.get());
    const auto width = static_cast<INT>(source.GetWidth());
    const auto height = static_cast<INT>(source.GetHeight());
    if (source.GetLastStatus() != Ok || width <= 0 || height <= 0 || width > 4096 || height > 4096) return {};
    constexpr int extent = 160;
    auto cover = std::make_shared<Bitmap>(extent, extent, PixelFormat32bppPARGB);
    Graphics graphics(cover.get());
    graphics.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    const int square = std::min(width, height);
    if (graphics.DrawImage(&source, Rect(0, 0, extent, extent), (width - square) / 2, (height - square) / 2,
                           square, square, UnitPixel) != Ok) return {};
    return cover;
}

void chevron(Graphics& graphics, float x, float y, Color color, bool up) {
    Pen pen(color, 1.65f);
    pen.SetLineJoin(LineJoinRound);
    const float ends = up ? y + 1.5f : y - 1.5f;
    const float tip = up ? y - 1.5f : y + 1.5f;
    const PointF points[]{{x - 4, ends}, {x, tip}, {x + 4, ends}};
    graphics.DrawLines(&pen, points, static_cast<INT>(std::size(points)));
}

void gearGlyph(Graphics& graphics, float x, float y, Color color) {
    std::array<PointF, 32> outline{};
    for (std::size_t index = 0; index < outline.size(); ++index) {
        const bool tooth = index % 4 == 1 || index % 4 == 2;
        const float radius = tooth ? 8.4f : 6.5f;
        const float angle = (static_cast<float>(index) + 0.5f) * 2 * std::numbers::pi_v<float> / outline.size();
        outline[index] = {x + radius * std::cos(angle), y + radius * std::sin(angle)};
    }
    Pen pen(color, 1.35f);
    pen.SetLineJoin(LineJoinRound);
    graphics.DrawPolygon(&pen, outline.data(), static_cast<INT>(outline.size()));
    graphics.DrawEllipse(&pen, x - 2.55f, y - 2.55f, 5.1f, 5.1f);
}

void lockGlyph(Graphics& graphics, float x, float y, Color color, bool locked) {
    Pen pen(color, 1.4f);
    GraphicsPath shackle;
    shackle.AddLine(x - 4, y + 1, x - 4, y - 3);
    shackle.AddArc(x - 4, y - 7, 8.0f, 8.0f, 180, 180);
    shackle.AddLine(x + 4, y - 3, x + 4, locked ? y + 1 : y - 1);
    graphics.DrawPath(&pen, &shackle);

    GraphicsPath body;
    roundedPath(body, {x - 6, y + 1, 12, 8}, 2);
    if (locked) {
        SolidBrush brush(color);
        graphics.FillPath(&brush, &body);
    } else {
        graphics.DrawPath(&pen, &body);
    }
}

void pinGlyph(Graphics& graphics, float x, float y, Color color, bool pinned) {
    const auto state = graphics.Save();
    graphics.TranslateTransform(x, y);
    graphics.RotateTransform(35);
    const PointF body[]{{-3.8f, -6}, {3.8f, -6}, {2, -4.5f}, {2, -1.3f}, {4.6f, 1.1f},
                        {4.6f, 2.2f}, {-4.6f, 2.2f}, {-4.6f, 1.1f}, {-2, -1.3f}, {-2, -4.5f}};
    Pen pen(color, 1.2f);
    pen.SetLineJoin(LineJoinRound);
    if (pinned) {
        SolidBrush fill(color);
        graphics.FillPolygon(&fill, body, static_cast<INT>(std::size(body)));
    } else {
        graphics.DrawPolygon(&pen, body, static_cast<INT>(std::size(body)));
    }
    graphics.DrawLine(&pen, 0.0f, 2.2f, 0.0f, 6.5f);
    graphics.Restore(state);
}

void windowIcon(Graphics& graphics, HICON icon, float x, float y, float extent, float scale, Color color) {
    if (icon) {
        const std::unique_ptr<Bitmap> bitmap(Bitmap::FromHICON(icon));
        if (bitmap && bitmap->GetLastStatus() == Ok && bitmap->GetWidth() && bitmap->GetHeight()) {
            const auto saved = graphics.Save();
            const int pixels = std::max(1L, std::lround(extent * scale));
            const Rect target(std::lround((x + extent / 2) * scale - pixels / 2.0f),
                              std::lround((y + extent / 2) * scale - pixels / 2.0f), pixels, pixels);
            graphics.ResetTransform();
            graphics.SetInterpolationMode(bitmap->GetWidth() == static_cast<UINT>(pixels) ?
                                          InterpolationModeNearestNeighbor : InterpolationModeHighQualityBicubic);
            graphics.SetPixelOffsetMode(PixelOffsetModeHalf);
            ImageAttributes attributes;
            attributes.SetWrapMode(WrapModeTileFlipXY);
            graphics.DrawImage(bitmap.get(), target, 0, 0, bitmap->GetWidth(), bitmap->GetHeight(), UnitPixel, &attributes);
            graphics.Restore(saved);
            return;
        }
    }
    stackGlyph(graphics, x + (extent - 17) / 2, y + (extent - 14) / 2, color);
}

int iconWidth(HICON icon) {
    ICONINFO info{};
    if (!icon || !GetIconInfo(icon, &info)) {
        return 0;
    }
    BITMAP pixels{};
    GetObjectW(info.hbmColor ? info.hbmColor : info.hbmMask, sizeof(pixels), &pixels);
    if (info.hbmColor) DeleteObject(info.hbmColor);
    if (info.hbmMask) DeleteObject(info.hbmMask);
    return pixels.bmWidth;
}

HICON executableIcon(const WindowId& id, bool allowGeneric) {
    const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, id.process);
    if (!process) {
        return nullptr;
    }
    wchar_t path[1024]{};
    DWORD length = static_cast<DWORD>(std::size(path));
    const BOOL havePath = QueryFullProcessImageNameW(process, 0, path, &length);
    CloseHandle(process);
    SHFILEINFOW info{};
    if (!havePath || !SHGetFileInfoW(path, 0, &info, sizeof(info), SHGFI_SYSICONINDEX)) {
        return nullptr;
    }
    SHSTOCKICONINFO application{};
    application.cbSize = sizeof(application);
    if (!allowGeneric && SUCCEEDED(SHGetStockIconInfo(SIID_APPLICATION, SHGSI_SYSICONINDEX, &application)) &&
        application.iSysImageIndex == info.iIcon) {
        return nullptr;
    }
    IImageList* images{};
    if (FAILED(SHGetImageList(SHIL_EXTRALARGE, IID_PPV_ARGS(&images)))) {
        return nullptr;
    }
    HICON icon{};
    images->GetIcon(info.iIcon, ILD_TRANSPARENT, &icon);
    images->Release();
    return icon;
}

HICON loadWindowIcon(const WindowId& id, UINT dpi, int pixels) {
    DWORD_PTR messageIcon{};
    const bool replied = SendMessageTimeoutW(id.handle, WM_GETICON, ICON_BIG, dpi, SMTO_ABORTIFHUNG | SMTO_BLOCK, 20, &messageIcon) != 0;
    const HICON large = messageIcon ? reinterpret_cast<HICON>(messageIcon) :
                                    reinterpret_cast<HICON>(GetClassLongPtrW(id.handle, GCLP_HICON));
    if (iconWidth(large) >= pixels) {
        return CopyIcon(large);
    }
    if (replied && !large) {
        SendMessageTimeoutW(id.handle, WM_GETICON, ICON_SMALL, dpi, SMTO_ABORTIFHUNG | SMTO_BLOCK, 20, &messageIcon);
    }
    const HICON smallIcon = !large && messageIcon ? reinterpret_cast<HICON>(messageIcon) :
                                                   reinterpret_cast<HICON>(GetClassLongPtrW(id.handle, GCLP_HICONSM));
    if (iconWidth(smallIcon) >= pixels) {
        return CopyIcon(smallIcon);
    }
    if (HICON fileIcon = executableIcon(id, !large && !smallIcon)) {
        return fileIcon;
    }
    return (large || smallIcon) ? CopyIcon(large ? large : smallIcon) : nullptr;
}

constexpr float sliderInset = 9;

void slider(Graphics& graphics, Box box, int percent, const Palette& color, bool hovered) {
    const float start = box.x + sliderInset;
    const float length = std::max(0.0f, box.width - sliderInset * 2);
    const float value = length * percent / 100.0f;
    const float y = box.y + box.height / 2;
    fill(graphics, {start, y - 2, length, 4}, 2, color.border);
    fill(graphics, {start, y - 2, value, 4}, 2, color.accent);
    const float radius = hovered ? 7.0f : 5.5f;
    SolidBrush button(color.accent);
    graphics.FillEllipse(&button, start + value - radius, y - radius, radius * 2, radius * 2);
}

} // namespace

IslandView::~IslandView() {
    for (const auto& [window, cached] : icons_) {
        if (cached.icon) {
            DestroyIcon(cached.icon);
        }
    }
}

HICON IslandView::icon(const WindowId& id, UINT dpi, int pixels) {
    auto [cached, inserted] = icons_.try_emplace(id.handle, CachedIcon{id});
    if (inserted || cached->second.dpi != dpi || cached->second.pixels != pixels) {
        if (cached->second.icon) {
            DestroyIcon(cached->second.icon);
        }
        cached->second.icon = loadWindowIcon(id, dpi, pixels);
        cached->second.dpi = dpi;
        cached->second.pixels = pixels;
    }
    return cached->second.icon;
}

bool IslandView::setEntries(std::vector<WindowEntry> minimized) {
    if (minimized == minimized_) {
        return false;
    }
    const WindowEntry* previous = entry(selected_);
    const WindowId selection = previous ? previous->id : WindowId{};
    minimized_ = std::move(minimized);
    const auto match = std::ranges::find(minimized_, selection, &WindowEntry::id);
    selected_ = match == minimized_.end() ? -1 : static_cast<int>(match - minimized_.begin());
    std::erase_if(icons_, [this](const auto& item) {
        if (std::ranges::find(minimized_, item.second.id, &WindowEntry::id) != minimized_.end()) {
            return false;
        }
        if (item.second.icon) {
            DestroyIcon(item.second.icon);
        }
        return true;
    });
    return true;
}

bool IslandView::setSettings(const IslandSettings& settings) {
    if (settings_ == settings) {
        return false;
    }
    if (settings.windowMode != settings_.windowMode && tab_ == IslandTab::Windows) {
        firstRow_ = 0;
        selected_ = -1;
    }
    settings_ = settings;
    if (!settings_.showMixer && tab_ == IslandTab::Audio) {
        setTab(IslandTab::Windows);
    }
    return true;
}

bool IslandView::setLevels(const std::vector<AudioLevel>& levels) {
    if (levels == levels_) {
        return false;
    }
    levels_ = levels;
    return true;
}

bool IslandView::setMedia(std::shared_ptr<const MediaTrack> track) {
    if (media_ == track) return false;
    media_ = std::move(track);
    if (!media_ || media_->cover != coverBytes_) {
        coverBitmap_.reset();
        coverBytes_.reset();
    }
    return true;
}

void IslandView::setExpanded(bool expanded) {
    expanded_ = expanded;
    settingsOpen_ = false;
    settingsDetail_ = IslandSettingsDetail::Overview;
    setTab(IslandTab::Windows);
    if (!expanded) {
        pinned_ = false;
    }
}

void IslandView::resetAnimation() {
    width_ = startWidth_ = targetWidth_ = compactWidth;
    height_ = startHeight_ = targetHeight_ = compactHeight;
    animationStart_ = 0;
}

void IslandView::setSettingsOpen(bool open) {
    settingsOpen_ = open;
    settingsDetail_ = IslandSettingsDetail::Overview;
    firstRow_ = 0;
    selected_ = -1;
    hover_ = {};
}

void IslandView::setSettingsPage(IslandSettingsPage page) {
    settingsPage_ = page;
    setSettingsDetail(IslandSettingsDetail::Overview);
}

void IslandView::setSettingsDetail(IslandSettingsDetail detail) {
    settingsDetail_ = detail;
    hover_ = {};
}

COLORREF IslandView::paletteColor() const {
    if (settingsDetail_ == IslandSettingsDetail::TextColor) {
        const COLORREF foreground = settings_.foreground();
        return foreground == CLR_INVALID ? Palette(settings_).ink.ToCOLORREF() : foreground;
    }
    return settings_.background();
}

float IslandView::settingsBodyHeight() const {
    switch (settingsDetail_) {
    case IslandSettingsDetail::Fonts: return 174;
    case IslandSettingsDetail::Language: return 78;
    case IslandSettingsDetail::AppDisplay: return 105;
    case IslandSettingsDetail::Overview:
        if (settingsPage_ == IslandSettingsPage::Appearance) return 284;
        if (settingsPage_ == IslandSettingsPage::General) return 238;
        return settingsHeight;
    default: return settingsHeight;
    }
}

std::array<COLORREF, islandSwatches.size()> IslandView::swatches() const {
    const auto* preset = settings_.theme();
    if (!preset) {
        return islandSwatches;
    }
    std::array<COLORREF, islandSwatches.size()> colors;
    colors.fill(CLR_INVALID);
    colors[0] = preset->background;
    colors[1] = preset->foreground;
    colors[2] = preset->accent;
    if (preset->extraColors) {
        std::ranges::copy(*preset->extraColors, colors.begin() + 3);
    }
    return colors;
}

void IslandView::setTab(IslandTab tab) {
    tab_ = tab;
    firstRow_ = 0;
    selected_ = -1;
    hover_ = {};
}

const WindowEntry* IslandView::entry(int index) const {
    return index >= 0 && static_cast<std::size_t>(index) < minimized_.size() ? &minimized_[index] : nullptr;
}

const AudioLevel* IslandView::level(int index) const {
    return index >= 0 && static_cast<std::size_t>(index) < levels_.size() ? &levels_[index] : nullptr;
}

int IslandView::rowCount() const {
    if (tab_ == IslandTab::Media) return 0;
    if (tab_ == IslandTab::Audio) {
        return std::max(0, static_cast<int>(levels_.size()) - 1);
    }
    return (static_cast<int>(minimized_.size()) + columns_ - 1) / columns_;
}

void IslandView::moveSelection(int x, int y) {
    const auto count = static_cast<int>(minimized_.size());
    if (settingsOpen_ || tab_ != IslandTab::Windows || count == 0) {
        return;
    }
    selected_ = selected_ < 0 ? firstRow_ * columns_ :
                std::clamp(selected_ + x + y * columns_, 0, count - 1);
    const int row = selected_ / columns_;
    firstRow_ = std::clamp(firstRow_, std::max(0, row - rowLimit_ + 1), row);
}

void IslandView::scroll(int direction) {
    if (!settingsOpen_ && tab_ != IslandTab::Media) {
        firstRow_ = std::clamp(firstRow_ + direction, 0, std::max(0, rowCount() - rowLimit_));
        selected_ = -1;
    }
}

bool IslandView::setHover(IslandHit hit) {
    if (hover_ == hit) {
        return false;
    }
    hover_ = hit;
    return true;
}

IslandHit IslandView::hitTest(POINT point) const {
    const float x = point.x / scale_;
    const float y = point.y / scale_;
    if (x >= 0 && y >= 0 && x < width_ && y < height_) {
        for (const auto& area : interactive_) {
            if (x >= area.x && x < area.x + area.width && y >= area.y && y < area.y + area.height) {
                return area.hit;
            }
        }
    }
    return {};
}

std::optional<IslandSliderTrack> IslandView::sliderTrack(IslandHit hit) const {
    const auto area = std::ranges::find(interactive_, hit, &InteractiveArea::hit);
    if (area == interactive_.end() || area->width <= sliderInset * 2) {
        return std::nullopt;
    }
    return IslandSliderTrack{(area->x + sliderInset) * scale_, (area->x + area->width - sliderInset) * scale_};
}

bool IslandView::draw(HWND window, const RECT& workArea, float dpiScale, bool animate) {
    const auto& strings = labels();
    const auto& windows = minimized_;
    const float workWidth = static_cast<float>(workArea.right - workArea.left);
    const float workHeight = static_cast<float>(workArea.bottom - workArea.top);
    const float userScale = dpiScale * settings_.scale();
    const float minWidth = settingsOpen_ ? 430.0f : expanded_ ? 350.0f : compactWidth;
    const float scale = std::max(0.25f, std::min({userScale, workHeight / (bodyTop + settingsHeight + settingsFooter + 8),
                                                  workWidth / (minWidth + 8)}));
    const float availableWidth = std::max(1.0f, workWidth / scale - 8);
    const float nextWidth = std::min(availableWidth, expanded_ ? panelWidth : compactWidth);
    const bool wide = nextWidth >= 540;
    const float margin = wide ? 38.0f : 28.0f;
    const bool audio = !settingsOpen_ && tab_ == IslandTab::Audio;
    const bool media = !settingsOpen_ && tab_ == IslandTab::Media;
    const bool windowList = !settingsOpen_ && tab_ == IslandTab::Windows;
    const bool grid = windowList && iconsOnly();
    const bool splitMixer = audio && wide && !levels_.empty();
    const float itemHeight = grid ? iconRowHeight : audio ? audioRowHeight : listRowHeight;
    const float footer = settingsOpen_ ? settingsFooter : panelPadding;

    columns_ = grid ? std::clamp(static_cast<int>((nextWidth - 2 * margin) / 66), 1, 8) :
               (windowList && wide && windows.size() > 1 ? 2 : 1);
    const float masterHeight = audio && !splitMixer && !levels_.empty() ? audioRowHeight : 0.0f;
    rowLimit_ = std::clamp(static_cast<int>((workHeight / scale - bodyTop - footer - masterHeight - 8) / itemHeight),
                           1, grid ? 3 : 5);
    const int count = rowCount();
    const int visibleRows = std::min(count, rowLimit_);
    firstRow_ = std::clamp(firstRow_, 0, std::max(0, count - rowLimit_));
    const float rowsHeight = visibleRows ? visibleRows * itemHeight : emptyHeight;
    const float bodyHeight = settingsOpen_ ? settingsBodyHeight() :
                             media ? (media_ ? (media_->duration > 0 ? 168.0f : 141.0f) : emptyHeight) :
                             splitMixer ? std::max(85.0f, rowsHeight) : masterHeight + rowsHeight;
    const float nextHeight = expanded_ ? bodyTop + bodyHeight + footer : compactHeight;

    const auto now = GetTickCount64();
    if (nextWidth != targetWidth_ || nextHeight != targetHeight_) {
        startWidth_ = std::min(width_, availableWidth);
        startHeight_ = height_;
        targetWidth_ = nextWidth;
        targetHeight_ = nextHeight;
        animationStart_ = now;
    }
    const float progress = animate && animationStart_ ?
                           std::min(1.0f, static_cast<float>(now - animationStart_) / 170.0f) : 1.0f;
    const float easing = 1 - (1 - progress) * (1 - progress) * (1 - progress);
    width_ = std::lerp(startWidth_, targetWidth_, easing);
    height_ = std::lerp(startHeight_, targetHeight_, easing);
    if (progress == 1.0f) {
        animationStart_ = 0;
    }
    scale_ = scale;
    const bool showExpanded = expanded_ && width_ >= std::min(nextWidth, 260.0f);

    SIZE size{std::max(1L, std::lround(width_ * scale)), std::max(1L, std::lround(height_ * scale))};
    POINT position = settings_.position(workArea, size);
    POINT source{};
    BLENDFUNCTION blending{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = size.cx;
    info.bmiHeader.biHeight = -size.cy;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* pixels{};
    const HBITMAP dib = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    const HDC canvas = CreateCompatibleDC(nullptr);
    if (!dib || !canvas) {
        if (dib) DeleteObject(dib);
        if (canvas) DeleteDC(canvas);
        return false;
    }

    interactive_.clear();
    {
        Bitmap bitmap(size.cx, size.cy, size.cx * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(pixels));
        Graphics graphics(&bitmap);
        graphics.Clear(Color(0, 0, 0, 0));
        graphics.ScaleTransform(scale, scale);
        graphics.SetSmoothingMode(SmoothingModeAntiAlias);
        graphics.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);

        const Palette color(settings_);
        const Color selectedTile = mix(color.tile, color.ink, 0.10f);
        const Color divider = mix(color.base, color.ink, 0.11f);
        const Box content{margin, bodyTop, std::max(1.0f, width_ - 2 * margin), bodyHeight};
        const FontFamily uiFont(islandFonts.front());
        const FontFamily chosenFont(islandFonts[settings_.fontIndex]);
        const FontFamily& islandFont = chosenFont.GetLastStatus() == Ok ? chosenFont : uiFont;
        const COLORREF foreground = settings_.foreground();
        const Color islandInk = foreground == CLR_INVALID ? color.ink : fromColorRef(foreground);
        const auto drawText = [&](std::wstring_view value, Box box, Color ink, float size,
                                  INT weight = FontStyleRegular, StringAlignment align = StringAlignmentNear) {
            if (!settingsOpen_ && foreground != CLR_INVALID) {
                ink = islandInk;
            }
            text(graphics, settingsOpen_ ? uiFont : islandFont, value, box, ink, size, weight, align, settings_.opacity < 70);
        };
        const auto hit = [this](IslandHit action, Box box) {
            interactive_.push_back({action, box.x, box.y, box.width, box.height});
        };
        const auto button = [&](IslandHit action, Box box, std::wstring_view label, bool selected) {
            if (selected || hover_ == action) {
                fill(graphics, box, box.height / 2, selected ? selectedTile : color.hover);
            }
            drawText(label, box, selected ? color.ink : color.secondary, 12, FontStyleBold, StringAlignmentCenter);
            hit(action, box);
        };
        const auto pinButton = [&](Box box, int index, bool pinned) {
            const IslandHit action{IslandHit::Pin, index};
            const bool hovered = hover_ == action;
            if (hovered || pinned) {
                fill(graphics, box, box.height / 2, hovered ? color.hover : selectedTile);
            }
            pinGlyph(graphics, box.x + box.width / 2, box.y + box.height / 2,
                     pinned || hovered ? color.accent : color.secondary, pinned);
            hit(action, box);
        };
        const auto scrollIndicator = [&](float top) {
            if (count > rowLimit_) {
                const float track = rowLimit_ * itemHeight - 10;
                const float thumb = std::max(16.0f, track * rowLimit_ / count);
                const float offset = (track - thumb) * firstRow_ / (count - rowLimit_);
                fill(graphics, {content.right() + 4, top + 5 + offset, 3, thumb}, 1.5f, color.secondary);
            }
        };

        GraphicsPath shape;
        islandPath(shape, width_, height_);
        if (atBottom()) {
            Matrix mirror(1.0f, 0.0f, 0.0f, -1.0f, 0.0f, height_);
            shape.Transform(&mirror);
        }
        SolidBrush surface(color.surface);
        graphics.FillPath(&surface, &shape);
        graphics.SetClip(&shape);
        Pen rule(divider, 1);

        if (!showExpanded) {
            const float center = width_ / 2;
            const float hitHeight = std::min(height_, compactHeight);
            const float top = atBottom() ? height_ - hitHeight : 0;
            const Box badge{center - 42, top + 4, 84, 24};
            if (hover_.kind == IslandHit::Expand) {
                fill(graphics, badge, 12, color.hover);
            }
            stackGlyph(graphics, center - 30, top + 8, color.secondary);
            drawText(std::to_wstring(windows.size()), {center - 11, top + 4, 32, 24}, color.ink, 13,
                     FontStyleBold, StringAlignmentCenter);
            chevron(graphics, center + 28, top + 16, color.secondary, atBottom());
            if (media_ && media_->playing) {
                musicGlyph(graphics, center + 42, top + 15, 0.53f, color.accent);
            }
            if (!expanded_) {
                const float hitWidth = std::min(compactWidth, width_);
                hit({IslandHit::Expand}, {center - hitWidth / 2, top, hitWidth, hitHeight});
            }
        } else if (settingsOpen_) {
            gearGlyph(graphics, content.x + 9, 24, color.accent);
            drawText(strings.settings, {content.x + 24, 8, content.width - 122, 30}, color.ink, 14, FontStyleBold);
        } else {
            const std::array actions{IslandHit{IslandHit::Tab, static_cast<int>(IslandTab::Windows)},
                                     IslandHit{IslandHit::Tab, static_cast<int>(IslandTab::Audio)},
                                     IslandHit{IslandHit::Tab, static_cast<int>(IslandTab::Media)}};
            const std::array labels{strings.minimized, strings.sound, strings.media};
            const std::array chipWidths{158.0f, 86.0f, 96.0f};
            const std::array iconCutoffs{138.0f, 71.0f, 76.0f};
            const float naturalWidth = settings_.showMixer ? 350.0f : 259.0f;
            const float fit = std::clamp((content.width - 104) / naturalWidth, 0.0f, 1.0f);
            float x = content.x;
            for (std::size_t index = 0; index < actions.size(); ++index) {
                if (index == 1 && !settings_.showMixer) continue;
                const bool selected = actions[index].index == static_cast<int>(tab_);
                const Box chip{x, 9, chipWidths[index] * fit, 29};
                const bool icons = chip.width >= iconCutoffs[index];
                const bool showCount = index == 0 && chip.width >= 119;
                if (selected || hover_ == actions[index]) {
                    fill(graphics, chip, 15, selected ? selectedTile : color.hover);
                }
                const Color ink = selected ? color.ink : color.secondary;
                if (icons) {
                    if (index == 1) {
                        speakerGlyph(graphics, chip.x + 11, 16, ink);
                    } else if (index == 0) {
                        stackGlyph(graphics, chip.x + 9, 16, ink);
                    } else {
                        musicGlyph(graphics, chip.x + 14, 23, 0.61f, media_ && media_->playing ? color.accent : ink);
                    }
                }
                const bool centered = !icons && !showCount;
                const float labelX = chip.x + (icons ? 31 : 2);
                drawText(labels[index], {labelX, chip.y, chip.right() - labelX - (showCount ? 27 : 2), chip.height},
                         ink, centered ? 12.0f : 13.0f, FontStyleBold, centered ? StringAlignmentCenter : StringAlignmentNear);
                if (showCount) {
                    const Color counter = settings_.autoMinimize ? color.secondary : color.amber;
                    drawText(std::to_wstring(minimized_.size()), {chip.right() - 26, chip.y, 22, chip.height},
                             counter, 11, FontStyleBold, StringAlignmentCenter);
                }
                hit(actions[index], chip);
                x = chip.right() + 5 * fit;
            }
        }

        if (showExpanded) {
            const Box pin{content.right() - 94, 9, 28, 29};
            if (pinned_ || hover_.kind == IslandHit::PanelPin) {
                fill(graphics, pin, 13, pinned_ ? selectedTile : color.hover);
            }
            lockGlyph(graphics, pin.x + pin.width / 2, 22, pinned_ ? color.accent : color.secondary, pinned_);
            hit({IslandHit::PanelPin}, pin);

            const Box gear{content.right() - 61, 9, 28, 29};
            if (settingsOpen_ || hover_.kind == IslandHit::Gear) {
                fill(graphics, gear, 13, selectedTile);
            }
            gearGlyph(graphics, gear.x + gear.width / 2, 24, settingsOpen_ ? color.accent : color.secondary);
            hit({IslandHit::Gear}, gear);
            const Box close{content.right() - 28, 9, 28, 29};
            if (hover_.kind == IslandHit::Collapse) {
                fill(graphics, close, 13, color.hover);
            }
            chevron(graphics, close.x + close.width / 2, 24, color.secondary, !atBottom());
            hit({IslandHit::Collapse}, close);
            graphics.DrawLine(&rule, content.x, headerHeight, content.right(), headerHeight);
        }

        if (showExpanded && windowList) {
            if (windows.empty()) {
                drawText(strings.noMinimized, content, color.secondary, 13, FontStyleRegular, StringAlignmentCenter);
            }
            constexpr float gap = 10;
            const float cellWidth = (content.width - gap * (columns_ - 1)) / columns_;
            const int bottom = std::min(static_cast<int>(windows.size()), (firstRow_ + visibleRows) * columns_);
            for (int index = firstRow_ * columns_; index < bottom; ++index) {
                const auto& item = windows[index];
                const int column = index % columns_;
                const float y = bodyTop + (index / columns_ - firstRow_) * itemHeight;
                const IslandHit action{IslandHit::Window, index};
                const bool active = hover_ == action || selected_ == index;
                if (grid) {
                    const int columnsInRow = std::min(columns_, static_cast<int>(windows.size()) - index + column);
                    const float offset = (columns_ - columnsInRow) * (cellWidth + gap) / 2;
                    const float center = content.x + offset + (cellWidth + gap) * column + cellWidth / 2;
                    const float tileWidth = std::max(1.0f, std::min(52.0f, cellWidth));
                    const Box box{center - tileWidth / 2, y + 3, tileWidth, 52};
                    fill(graphics, box, 16, active ? selectedTile : color.tile);
                    constexpr float extent = 34;
                    windowIcon(graphics, icon(item.id, std::lround(dpiScale * 96), std::lround(extent * scale)),
                               center - extent / 2, y + 29 - extent / 2, extent, scale, color.secondary);
                    pinButton({box.right() - 9, y + 2, 18, 18}, index, item.pinned);
                    hit(action, box);
                } else {
                    const Box box{content.x + column * (cellWidth + gap), y + 2, cellWidth, listRowHeight - 7};
                    fill(graphics, box, 13, active ? selectedTile : color.tile);
                    constexpr float extent = 25;
                    const Box iconTile{box.x + 8, box.y + 6, 33, 33};
                    fill(graphics, iconTile, 10, mix(color.tile, color.ink, 0.06f));
                    windowIcon(graphics, icon(item.id, std::lround(dpiScale * 96), std::lround(extent * scale)),
                               iconTile.x + 4, iconTile.y + 4, extent, scale, color.secondary);
                    drawText(item.title, {box.x + 48, box.y, box.width - 89, box.height}, color.ink, 14);
                    pinButton({box.right() - 34, box.y + 9, 27, 27}, index, item.pinned);
                    hit(action, box);
                }
            }
            scrollIndicator(bodyTop);
        } else if (showExpanded && audio) {
            const auto drawLevel = [&](int index, Box row, bool prominent) {
                const auto& level = levels_[index];
                fill(graphics, row, prominent ? 18 : 11, color.tile);
                const float labelHeight = prominent ? 39.0f : 24.0f;
                const float percentWidth = prominent ? 65.0f : 46.0f;
                drawText(level.label, {row.x + 13, row.y + 2, row.width - percentWidth - 26, labelHeight},
                         color.ink, 13, index == 0 ? FontStyleBold : FontStyleRegular);
                drawText(std::to_wstring(level.percent) + L"%", {row.right() - percentWidth - 12, row.y + 2, percentWidth, labelHeight},
                         color.accent, prominent ? 21 : 12, FontStyleBold, StringAlignmentFar);
                const Box track{row.x + 4, row.y + labelHeight, row.width - 8, row.height - labelHeight - 2};
                const IslandHit action{IslandHit::Volume, index};
                slider(graphics, track, level.percent, color, hover_ == action);
                hit(action, track);
            };
            if (levels_.empty()) {
                drawText(strings.noOutput, content, color.secondary, 13, FontStyleRegular, StringAlignmentCenter);
            } else {
                const float masterWidth = splitMixer ? content.width * 0.42f : content.width;
                drawLevel(0, {content.x, bodyTop, masterWidth, splitMixer ? 76.0f : audioRowHeight - 4}, splitMixer);
                const float rightX = splitMixer ? content.x + masterWidth + 26 : content.x;
                const float rightY = splitMixer ? bodyTop : bodyTop + audioRowHeight;
                const float rightWidth = content.right() - rightX;
                if (splitMixer) {
                    graphics.DrawLine(&rule, rightX - 13, bodyTop + 3, rightX - 13, content.bottom() - 6);
                }
                for (int row = 0; row < visibleRows; ++row) {
                    drawLevel(1 + firstRow_ + row, {rightX, rightY + audioRowHeight * row,
                                                   rightWidth, audioRowHeight - 5}, false);
                }
                if (!count) {
                    drawText(strings.noAudioApps, {rightX, rightY, rightWidth, emptyHeight},
                             color.secondary, 13, FontStyleRegular, StringAlignmentCenter);
                }
                scrollIndicator(rightY);
            }
        } else if (showExpanded && media) {
            if (!media_) {
                drawText(strings.noMedia, content, color.secondary, 13, FontStyleRegular, StringAlignmentCenter);
            } else {
                const auto& track = *media_;
                const float center = content.x + content.width / 2;
                const float width = std::min(content.width, 436.0f);
                const Box card{center - width / 2, content.y + 3, width, content.height - 3};
                fill(graphics, card, 19, color.tile);
                const Box cover{card.x + 14, card.y + 12, 62, 62};
                fill(graphics, cover, 12, color.hover);
                if (track.cover && track.cover != coverBytes_) {
                    coverBytes_ = track.cover;
                    coverBitmap_ = decodeCover(*coverBytes_);
                }
                if (coverBitmap_) {
                    const auto state = graphics.Save();
                    GraphicsPath round;
                    roundedPath(round, cover, 12);
                    graphics.SetClip(&round, CombineModeIntersect);
                    graphics.SetInterpolationMode(InterpolationModeHighQualityBicubic);
                    graphics.DrawImage(coverBitmap_.get(), cover.rect());
                    graphics.Restore(state);
                } else {
                    musicGlyph(graphics, cover.x + 27, cover.y + 30, 1.14f, color.accent);
                }

                const float labelX = cover.right() + 13;
                const float labelWidth = card.right() - labelX - 15;
                const std::wstring_view title = track.title.empty() ? std::wstring_view(strings.untitledTrack) : std::wstring_view(track.title);
                const float titleY = cover.y + (track.artist.empty() ? 16.0f : 5.0f);
                drawText(title, {labelX, titleY, labelWidth, 29}, color.ink, 17, FontStyleBold);
                drawText(track.artist, {labelX, titleY + 27, labelWidth, 24}, color.secondary, 13);

                if (track.duration > 0) {
                    const float fraction = mediaSeekPreview_ ? static_cast<float>(*mediaSeekPreview_) / mediaSeekSteps :
                        static_cast<float>(static_cast<double>(track.position) / static_cast<double>(track.duration));
                    const auto elapsed = mediaSeekPreview_ ?
                        static_cast<std::int64_t>(static_cast<double>(track.duration) * fraction) : track.position;
                    const float timeWidth = track.duration >= 3600000 ? 59.0f : 44.0f;
                    const float timeY = cover.bottom() + 7;
                    drawText(mediaTime(elapsed), {card.x + 14, timeY, timeWidth, 23}, color.secondary, 11);
                    drawText(mediaTime(track.duration), {card.right() - 14 - timeWidth, timeY, timeWidth, 23},
                             color.secondary, 11, FontStyleRegular, StringAlignmentFar);

                    const IslandHit seek{IslandHit::MediaSeek};
                    const Box trackBox{card.x + 10 + timeWidth, timeY, card.width - 2 * (10 + timeWidth), 23};
                    const float start = trackBox.x + sliderInset;
                    const float length = trackBox.width - 2 * sliderInset;
                    const float middle = trackBox.y + trackBox.height / 2;
                    const float value = length * fraction;
                    fill(graphics, {start, middle - 2.5f, length, 5}, 2.5f, color.border);
                    fill(graphics, {start, middle - 2.5f, value, 5}, 2.5f, color.accent);
                    if (track.canSeek) {
                        hit(seek, trackBox);
                        if (hover_ == seek || mediaSeekPreview_) {
                            SolidBrush brush(color.accent);
                            graphics.FillEllipse(&brush, start + value - 5, middle - 5, 10.0f, 10.0f);
                        }
                    }
                }

                const float controlsY = card.bottom() - 33;
                const auto transport = [&](IslandHit::Kind kind, float x, bool enabled) {
                    const bool primary = kind == IslandHit::MediaPlayPause;
                    const float diameter = primary ? 40.0f : 34.0f;
                    const Box box{x - diameter / 2, controlsY - diameter / 2, diameter, diameter};
                    const IslandHit action{kind};
                    const bool hovered = enabled && hover_ == action;
                    if (primary || hovered) {
                        fill(graphics, box, diameter / 2, hovered ? color.border : color.hover);
                    }
                    transportGlyph(graphics, x, controlsY, kind, track.playing,
                                   enabled ? (primary ? color.accent : color.ink) : color.border);
                    if (enabled) hit(action, box);
                };
                transport(IslandHit::MediaPrevious, center - 60, track.canPrevious);
                transport(IslandHit::MediaPlayPause, center, track.canPlayPause);
                transport(IslandHit::MediaNext, center + 60, track.canNext);
            }
        } else if (showExpanded && settingsOpen_) {
            const float x = content.x;
            const float right = content.right();
            const float formTop = bodyTop + 44;
            const auto sectionTitle = [&](std::wstring_view label, float y) {
                drawText(label, {x + 3, y, content.width - 6, 22}, color.ink, 13, FontStyleBold);
            };
            const auto segments = [&](IslandHit::Kind kind, float y, const auto& options, int selected) {
                fill(graphics, {x, y, content.width, 30}, 15, color.tile);
                const float segment = (content.width - 6) / static_cast<float>(options.size());
                for (int index = 0; index < static_cast<int>(options.size()); ++index) {
                    button({kind, index}, {x + 3 + segment * static_cast<float>(index), y + 3, segment, 24},
                           options[index], index == selected);
                }
            };
            const auto range = [&](IslandHit action, float y, std::wstring_view label, int value, int lower, int upper) {
                drawText(label, {x + 3, y, content.width - 65, 22}, color.ink, 13, FontStyleBold);
                drawText(std::to_wstring(value) + L"%", {right - 56, y, 53, 22}, color.accent, 12,
                         FontStyleBold, StringAlignmentFar);
                const Box track{x, y + 24, content.width, 24};
                slider(graphics, track, (value - lower) * 100 / (upper - lower), color, hover_ == action);
                hit(action, track);
            };
            const auto preview = [&](float y) {
                const Box box{x, y, content.width, 27};
                fill(graphics, box, 11, color.border);
                fill(graphics, {x + 1, y + 1, content.width - 2, 25}, 10, color.base);
                text(graphics, islandFont, strings.fontSample, box, islandInk, 15, FontStyleRegular,
                     StringAlignmentCenter, false);
            };

            const auto backButton = [&] {
                const Box box{x, bodyTop, 76, 30};
                fill(graphics, box, 15, color.tile);
                button({IslandHit::SettingsDetail, static_cast<int>(IslandSettingsDetail::Overview)}, box, strings.back, false);
            };
            const auto choicesHeader = [&](std::wstring_view label) {
                backButton();
                drawText(label, {x + 88, bodyTop, content.width - 88, 30}, color.ink, 14, FontStyleBold);
            };
            const auto choiceBox = [&](int index, int columns) {
                constexpr float gap = 8;
                const float width = (content.width - static_cast<float>(columns - 1) * gap) / static_cast<float>(columns);
                return Box{x + static_cast<float>(index % columns) * (width + gap),
                           bodyTop + 40 + 27.0f * static_cast<float>(index / columns), width, 24};
            };
            const auto choice = [&](IslandHit action, Box box, std::wstring_view label, bool selected,
                                    const FontFamily& family, float leftInset = 10.0f) {
                fill(graphics, box, 9, selected ? selectedTile : hover_ == action ? color.hover : color.tile);
                text(graphics, family, label, {box.x + leftInset, box.y, box.width - leftInset - 5, box.height},
                     selected ? color.ink : color.secondary, 12, selected ? FontStyleBold : FontStyleRegular,
                     StringAlignmentNear, settings_.opacity < 70);
                hit(action, box);
            };
            const auto settingsLink = [&](IslandSettingsDetail detail, float y, std::wstring_view label, std::wstring_view value) {
                const Box row{x, y, content.width, 32};
                const IslandHit action{IslandHit::SettingsDetail, static_cast<int>(detail)};
                fill(graphics, row, 13, hover_ == action ? color.hover : color.tile);
                drawText(label, {x + 11, y, content.width / 2 - 11, 32}, color.ink, 13);
                drawText(value, {x + content.width / 2, y, content.width / 2 - 28, 32}, color.secondary, 12,
                         FontStyleRegular, StringAlignmentFar);
                chevron(graphics, right - 16, y + 16, color.secondary, false);
                hit(action, row);
            };

            if (settingsDetail_ == IslandSettingsDetail::Themes) {
                choicesHeader(strings.theme);
                auto customSettings = settings_;
                customSettings.selectTheme(0);
                const Palette customColors(customSettings);
                for (int index = 0; index <= static_cast<int>(islandThemes.size()); ++index) {
                    const auto* preset = index == 0 ? nullptr : &islandThemes[index - 1];
                    const Box box = choiceBox(index, 2);
                    choice({IslandHit::Theme, index}, box, preset ? preset->name : strings.customTheme,
                           index == settings_.themeIndex, uiFont, 42);
                    fill(graphics, {box.x + 8, box.y + 6, 12, 12}, 3, color.border);
                    fill(graphics, {box.x + 9, box.y + 7, 10, 10}, 2, preset ? fromColorRef(preset->background) : customColors.base);
                    fill(graphics, {box.x + 23, box.y + 6, 12, 12}, 3, preset ? fromColorRef(preset->accent) : customColors.accent);
                }
            } else if (settingsDetail_ == IslandSettingsDetail::Fonts) {
                choicesHeader(strings.font);
                for (int index = 0; index < static_cast<int>(islandFonts.size()); ++index) {
                    const FontFamily option(islandFonts[index]);
                    choice({IslandHit::Font, index}, choiceBox(index, 2), islandFonts[index], index == settings_.fontIndex,
                           option.GetLastStatus() == Ok ? option : uiFont);
                }
                preview(bodyTop + 134);
            } else if (settingsDetail_ == IslandSettingsDetail::Language) {
                choicesHeader(strings.language);
                for (int index = 0; index < static_cast<int>(languageNames.size()); ++index) {
                    choice({IslandHit::Language, index}, choiceBox(index, 2), languageNames[index],
                           index == static_cast<int>(settings_.language), uiFont);
                }
            } else if (settingsDetail_ == IslandSettingsDetail::AppDisplay) {
                choicesHeader(strings.appDisplay);
                for (int index = 0; index < static_cast<int>(strings.windowModes.size()); ++index) {
                    choice({IslandHit::WindowMode, index}, choiceBox(index, 1), strings.windowModes[index],
                           index == static_cast<int>(settings_.windowMode), uiFont);
                }
            } else if (settingsDetail_ == IslandSettingsDetail::BackgroundColor || settingsDetail_ == IslandSettingsDetail::TextColor) {
                const bool textPalette = settingsDetail_ == IslandSettingsDetail::TextColor;
                const auto* preset = settings_.theme();
                const COLORREF selected = paletteColor();
                const Color swatchColor = fromColorRef(selected);
                backButton();
                drawText(textPalette ? strings.textColor : strings.color, {x + 88, bodyTop, content.width - 186, 30},
                         color.ink, 14, FontStyleBold);
                fill(graphics, {right - 90, bodyTop + 6, 19, 18}, 5, color.border);
                fill(graphics, {right - 89, bodyTop + 7, 17, 16}, 4, swatchColor);
                drawText(colorHex(selected), {right - 66, bodyTop, 64, 30}, color.secondary, 12, FontStyleBold,
                         StringAlignmentFar);

                const auto colors = swatches();
                const int columns = preset && !preset->extraColors ? 3 : 6;
                constexpr float gap = 7;
                const float swatchWidth = (content.width - static_cast<float>(columns - 1) * gap) / static_cast<float>(columns);
                for (int index = 0; index < static_cast<int>(colors.size()) && colors[index] != CLR_INVALID; ++index) {
                    const Box box{x + (swatchWidth + gap) * (index % columns), bodyTop + 47 + 37.0f * (index / columns),
                                  swatchWidth, 30};
                    const auto value = colors[index];
                    const IslandHit action{IslandHit::Swatch, index};
                    const bool emphasized = value == selected || hover_ == action;
                    fill(graphics, box, 9, emphasized ? color.ink : color.border);
                    const float inset = emphasized ? 2.0f : 1.0f;
                    fill(graphics, {box.x + inset, box.y + inset, box.width - 2 * inset, box.height - 2 * inset},
                         7, fromColorRef(value));
                    hit(action, box);
                }

                const std::array channels{GetRValue(selected), GetGValue(selected), GetBValue(selected)};
                const std::array tints{Color(255, 222, 84, 105), Color(255, 66, 167, 130), Color(255, 63, 135, 214)};
                for (int channel = 0; channel < static_cast<int>(channels.size()); ++channel) {
                    const float y = bodyTop + 129 + 36.0f * static_cast<float>(channel);
                    const IslandHit action{IslandHit::ColorChannel, channel};
                    drawText(strings.colorChannels[channel], {x + 3, y, 80, 28}, color.ink, 13);
                    drawText(std::to_wstring(channels[channel]), {right - 38, y, 35, 28}, color.secondary, 12,
                             FontStyleBold, StringAlignmentFar);
                    const Box track{x + 84, y, content.width - 129, 28};
                    auto channelPalette = color;
                    channelPalette.accent = tints[channel];
                    slider(graphics, track, (channels[channel] * 100 + 127) / 255, channelPalette, hover_ == action);
                    hit(action, track);
                }
                if (textPalette) {
                    const Box automatic{x, bodyTop + 235, content.width, 28};
                    fill(graphics, automatic, 14, color.tile);
                    const COLORREF override = preset ? settings_.themeForeground : settings_.textColor;
                    button({IslandHit::AutomaticTextColor}, automatic, preset ? strings.themeTextColor : strings.automaticColor,
                           override == CLR_INVALID);
                }
                preview(bodyTop + 272);
            } else {
                segments(IslandHit::SettingsPage, bodyTop, strings.settingsPages, static_cast<int>(settingsPage_));
                if (settingsPage_ == IslandSettingsPage::Layout) {
                    range({IslandHit::Size}, formTop, strings.size, settings_.scalePercent, minimumScale, maximumScale);
                    std::array<std::wstring, islandScalePresets.size()> sizes;
                    std::ranges::transform(islandScalePresets, sizes.begin(), [](int value) { return std::to_wstring(value) + L"%"; });
                    const auto preset = std::ranges::find(islandScalePresets, settings_.scalePercent);
                    segments(IslandHit::SizePreset, formTop + 53, sizes, static_cast<int>(preset - islandScalePresets.begin()));
                    sectionTitle(strings.edge, formTop + 96);
                    segments(IslandHit::Edge, formTop + 120, strings.edges, static_cast<int>(settings_.edge));
                    sectionTitle(strings.alignment, formTop + 163);
                    segments(IslandHit::Alignment, formTop + 187, strings.alignments, static_cast<int>(settings_.alignment));
                } else if (settingsPage_ == IslandSettingsPage::Appearance) {
                    const auto* preset = settings_.theme();
                    settingsLink(IslandSettingsDetail::Themes, formTop, strings.theme, preset ? preset->name : strings.customTheme);

                    const auto colorButton = [&](IslandSettingsDetail detail, float y, std::wstring_view label, COLORREF value,
                                                 std::wstring_view description) {
                        const IslandHit action{IslandHit::SettingsDetail, static_cast<int>(detail)};
                        const Box row{x, y, content.width, 32};
                        fill(graphics, row, 13, hover_ == action ? color.hover : color.tile);
                        drawText(label, {x + 11, y, content.width - 179, 32}, color.ink, 13);
                        fill(graphics, {right - 159, y + 7, 19, 18}, 5, color.border);
                        fill(graphics, {right - 158, y + 8, 17, 16}, 4, fromColorRef(value));
                        drawText(description, {right - 134, y, 124, 32}, color.secondary, 12, FontStyleRegular,
                                 StringAlignmentFar);
                        hit(action, row);
                    };
                    const COLORREF background = settings_.background();
                    colorButton(IslandSettingsDetail::BackgroundColor, formTop + 37, strings.color, background, colorHex(background));
                    const auto textDescription = preset && settings_.themeForeground == CLR_INVALID ? std::wstring(strings.themeTextColor) :
                                                 foreground == CLR_INVALID ? std::wstring(strings.automatic) : colorHex(foreground);
                    colorButton(IslandSettingsDetail::TextColor, formTop + 73, strings.textColor, islandInk.ToCOLORREF(), textDescription);
                    range({IslandHit::Opacity}, formTop + 106, strings.opacity, settings_.opacity, minimumOpacity, 100);
                    settingsLink(IslandSettingsDetail::Fonts, formTop + 159, strings.font, islandFonts[settings_.fontIndex]);
                    preview(formTop + 203);
                } else {
                    settingsLink(IslandSettingsDetail::AppDisplay, formTop, strings.appDisplay,
                                 strings.windowModeNames[static_cast<std::size_t>(settings_.windowMode)]);
                    settingsLink(IslandSettingsDetail::Language, formTop + 37, strings.language,
                                 languageNames[static_cast<std::size_t>(settings_.language)]);
                    const auto toggle = [&](IslandHit action, float y, std::wstring_view label, bool enabled) {
                        const Box row{x, y, content.width, 30};
                        fill(graphics, row, 13, hover_ == action ? color.hover : color.tile);
                        drawText(label, {x + 11, y, content.width - 61, 30}, color.ink, 13);
                        const float track = right - 48;
                        fill(graphics, {track, y + 6, 35, 18}, 9, enabled ? color.accent : color.border);
                        fill(graphics, {track + (enabled ? 20.0f : 3.0f), y + 9, 12, 12}, 6, enabled ? color.base : color.ink);
                        hit(action, row);
                    };
                    toggle({IslandHit::AutoMinimize}, formTop + 83, strings.autoMinimize, settings_.autoMinimize);
                    toggle({IslandHit::ShowMixer}, formTop + 117, strings.showMixer, settings_.showMixer);
                    toggle({IslandHit::ShowCompact}, formTop + 151, strings.showCompact, settings_.showCompact);
                }
            }
            graphics.DrawLine(&rule, content.x, content.bottom(), content.right(), content.bottom());
            button({IslandHit::Quit}, {content.right() - 65, content.bottom() + 3, 61, 26}, strings.quit, false);
        }

        graphics.ResetClip();
        Pen outline(divider, 1);
        graphics.DrawPath(&outline, &shape);
    }

    const HGDIOBJ previous = SelectObject(canvas, dib);
    UpdateLayeredWindow(window, nullptr, &position, &size, canvas, &source, 0, &blending, ULW_ALPHA);
    SelectObject(canvas, previous);
    DeleteDC(canvas);
    DeleteObject(dib);
    return progress < 1;
}
