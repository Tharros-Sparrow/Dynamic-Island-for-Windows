#include "island_view.h"
#include "windows_resources.h"

#include <objidl.h>
#include <gdiplus.h>
#include <commctrl.h>
#include <commoncontrols.h>
#include <d2d1.h>
#include <dwrite.h>
#include <shellapi.h>
#include <wincodec.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <numbers>
#include <string_view>

namespace {

using namespace Gdiplus;

constexpr float maxPanelWidth = 610;
constexpr float headerHeight = 46;
constexpr float headerSpace = 52;
constexpr float panelPadding = 18;
constexpr float settingsFooter = 43;
constexpr float listRowHeight = 52;
constexpr float iconRowHeight = 63;
constexpr float audioRowHeight = 55;
constexpr float notificationRowHeight = 72;
constexpr float notificationsHeaderHeight = 36;
constexpr float notificationBannerWidth = 428;
constexpr float notificationBannerHeight = 111;
constexpr float notificationReplyHeight = 41;
constexpr float notificationReplyErrorHeight = 18;
constexpr float batteryWidth = 70;
constexpr float batteryOverflowWidth = 32;
constexpr float sideCompactWidth = 56;
constexpr float sidePadding = 24;
constexpr float sideCompactPitch = 41;
constexpr float sideIconOffset = 12;
constexpr float sideBellHeight = 30;
constexpr float sideArrowHeight = 2 * sideIconOffset;
constexpr float cornerSnapDistance = 32;
constexpr float sideNavigationWidth = 44;
constexpr float sideNavigationItemSize = 28;
constexpr float sideNavigationPitch = 36;
constexpr float sideWindowIconWidth = 112;
constexpr float sideWindowIconRowHeight = 52;
constexpr float sideWindowNamedWidth = 248;
constexpr float sideCompactLength = 2 * sidePadding + sideBellHeight + sideCompactPitch + sideArrowHeight;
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
    Color lowBattery;
    Color criticalBattery;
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
        lowBattery = light ? Color(255, 145, 97, 0) : Color(255, 255, 214, 72);
        criticalBattery = light ? Color(255, 179, 28, 37) : Color(255, 255, 94, 103);
        tile = mix(base, ink, 0.08f);
        hover = mix(base, ink, 0.15f);
        border = mix(base, ink, 0.25f);
    }

    Color batteryInk(BatteryCharge charge) const {
        return charge == BatteryCharge::Critical ? criticalBattery : charge == BatteryCharge::Low ? lowBattery : secondary;
    }

    Color notificationInk(NotificationKind kind) const {
        return kind == NotificationKind::BatteryCritical ? criticalBattery : kind == NotificationKind::BatteryLow ? lowBattery : accent;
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

POINT framePosition(const RECT& area, SIZE size, float x, float y) {
    return {area.left + std::lround(std::max(0L, area.right - area.left - size.cx) * x),
            area.top + std::lround(std::max(0L, area.bottom - area.top - size.cy) * y)};
}

void islandPath(GraphicsPath& path, float width, float height, float attachment, float stretch) {
    const float edge = 0.5f;
    const Box bounds{edge, edge, width - 2 * edge, height - 2 * edge};
    if (bounds.width <= 0 || bounds.height <= 0) {
        path.AddRectangle(RectF(0, 0, width, height));
        return;
    }

    // The edge-facing corners become concave as the surface meets the screen edge.
    const float floatingRadius = std::min({34.0f, bounds.width / 2, bounds.height / 2});
    const float joinRadius = std::min({22.0f, bounds.width / 9, bounds.height / 3});
    const float corner = std::lerp(floatingRadius, -joinRadius, attachment);
    const float aspect = 1 + stretch;
    const float cornerX = std::min(std::abs(corner) * aspect, bounds.width / 2);
    const float cornerY = std::min(std::abs(corner) / aspect, bounds.height / 2);
    const float joinX = corner < 0 ? cornerX : 0;
    const float left = bounds.x + joinX;
    const float right = bounds.right() - joinX;
    const float sideY = bounds.y + cornerY;
    const float bottom = bounds.bottom();
    const float backRadius = corner >= 0 ? floatingRadius : std::min(34.0f, bottom - sideY);
    const float backX = std::min(backRadius * aspect, (right - left) / 2);
    const float backY = std::min(backRadius / aspect, bottom - sideY);
    const float topInset = corner > 0 ? cornerX : 0;

    path.AddLine(bounds.x + topInset, bounds.y, bounds.right() - topInset, bounds.y);
    if (corner > 0) {
        path.AddArc(right - 2 * cornerX, bounds.y, 2 * cornerX, 2 * cornerY, 270, 90);
    } else if (corner < 0) {
        path.AddArc(right, bounds.y, 2 * cornerX, 2 * cornerY, 270, -90);
    }
    path.AddLine(right, sideY, right, bottom - backY);
    path.AddArc(right - 2 * backX, bottom - 2 * backY, 2 * backX, 2 * backY, 0, 90);
    path.AddArc(left, bottom - 2 * backY, 2 * backX, 2 * backY, 90, 90);
    path.AddLine(left, bottom - backY, left, sideY);
    if (corner > 0) {
        path.AddArc(left, bounds.y, 2 * cornerX, 2 * cornerY, 180, 90);
    } else if (corner < 0) {
        path.AddArc(left - 2 * cornerX, bounds.y, 2 * cornerX, 2 * cornerY, 0, -90);
    }
    path.CloseFigure();
}

void cornerPath(GraphicsPath& path, float width, float height, float stretch, bool farCorner) {
    // In canonical coordinates the corner is at the top left. The two free edges meet at a convex arc.
    const float joinX = std::min(width / 5, 22.0f * (1 + stretch));
    const float joinY = std::min(height / 5, 22.0f / (1 + stretch));
    const float right = width - joinX;
    const float bottom = height - joinY;
    const float radius = std::min({34.0f, right - joinX, bottom - joinY});

    path.AddLine(0.0f, 0.0f, width, 0.0f);
    path.AddArc(right, 0.0f, 2 * joinX, 2 * joinY, 270, -90);
    path.AddLine(right, joinY, right, bottom - radius);
    path.AddArc(right - 2 * radius, bottom - 2 * radius, 2 * radius, 2 * radius, 0, 90);
    path.AddLine(right - radius, bottom, joinX, bottom);
    path.AddArc(0.0f, bottom, 2 * joinX, 2 * joinY, 270, -90);
    path.AddLine(0.0f, height, 0.0f, 0.0f);
    path.CloseFigure();
    if (farCorner) {
        Matrix mirror(-1, 0, 0, 1, width, 0);
        path.Transform(&mirror);
    }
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
          INT weight, StringAlignment align, bool translucent, bool wrap = false) {
    if (box.width <= 0 || value.empty()) {
        return;
    }
    Font font(&family, size, weight, UnitPixel);
    StringFormat format;
    format.SetFormatFlags(wrap ? StringFormatFlagsLineLimit : StringFormatFlagsNoWrap | StringFormatFlagsLineLimit);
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

bool mayContainEmoji(std::wstring_view value) {
    return std::ranges::any_of(value, [](wchar_t ch) {
        return (ch >= 0xD800 && ch <= 0xDBFF) || (ch >= 0x2194 && ch <= 0x2BFF) ||
               ch == 0xFE0F || ch == 0x00A9 || ch == 0x00AE || ch == 0x203C || ch == 0x2049 ||
               ch == 0x20E3 || ch == 0x2122 || ch == 0x2139 || ch == 0x3030 || ch == 0x303D ||
               ch == 0x3297 || ch == 0x3299;
    });
}

bool drawColorText(Graphics& graphics, const FontFamily& family, std::wstring_view value, Box box,
                   Color color, float size, INT weight, float scale) {
    if (box.width <= 0 || box.height <= 0 || !mayContainEmoji(value)) return false;
    static const auto direct2d = acquireCom<ID2D1Factory>([](auto** output) {
        return D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, output);
    });
    static const auto directWrite = acquireCom<IDWriteFactory>([](auto** output) {
        return DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(output));
    });
    if (!direct2d || !directWrite) return false;

    wchar_t fontName[LF_FACESIZE]{};
    if (family.GetFamilyName(fontName) != Ok) return false;
    const auto format = acquireCom<IDWriteTextFormat>([&](auto** output) {
        return directWrite->CreateTextFormat(fontName, nullptr,
            weight == FontStyleBold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"", output);
    });
    if (!format) return false;
    const auto ellipsis = acquireCom<IDWriteInlineObject>([&](auto** output) {
        return directWrite->CreateEllipsisTrimmingSign(format.get(), output);
    });
    if (!ellipsis) return false;
    const DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
    if (FAILED(format->SetTrimming(&trimming, ellipsis.get())) ||
        FAILED(format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP)) ||
        FAILED(format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER))) return false;

    // The layered window uses premultiplied alpha. Composite the rendered text into its existing GDI+ frame.
    const auto wic = acquireCom<IWICImagingFactory>([](auto** output) {
        return CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(output));
    });
    if (!wic) return false;
    const auto width = static_cast<UINT>(std::ceil(box.width * scale));
    const auto height = static_cast<UINT>(std::ceil(box.height * scale));
    const auto surface = acquireCom<IWICBitmap>([&](auto** output) {
        return wic->CreateBitmap(width, height, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, output);
    });
    if (!surface) return false;
    const auto properties = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96 * scale, 96 * scale);
    const auto target = acquireCom<ID2D1RenderTarget>([&](auto** output) {
        return direct2d->CreateWicBitmapRenderTarget(surface.get(), properties, output);
    });
    if (!target) return false;
    const auto brush = acquireCom<ID2D1SolidColorBrush>([&](auto** output) {
        return target->CreateSolidColorBrush(D2D1::ColorF(color.GetValue() & 0xFFFFFFu, color.GetAlpha() / 255.0f), output);
    });
    if (!brush) return false;
    target->BeginDraw();
    target->Clear(D2D1::ColorF(0u, 0.0f));
    target->DrawText(value.data(), static_cast<UINT32>(value.size()), format.get(),
                     D2D1::RectF(0, 0, box.width, box.height), brush.get(),
                     D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT | D2D1_DRAW_TEXT_OPTIONS_CLIP);
    if (FAILED(target->EndDraw())) return false;

    const auto pixels = acquireCom<IWICBitmapLock>([&](auto** output) {
        return surface->Lock(nullptr, WICBitmapLockRead, output);
    });
    if (!pixels) return false;
    UINT stride{}, bytes{};
    BYTE* data{};
    if (FAILED(pixels->GetStride(&stride)) || FAILED(pixels->GetDataPointer(&bytes, &data))) return false;
    Bitmap bitmap(static_cast<INT>(width), static_cast<INT>(height), static_cast<INT>(stride), PixelFormat32bppPARGB, data);
    return graphics.DrawImage(&bitmap, RectF(box.x, box.y, static_cast<float>(width) / scale,
                                            static_cast<float>(height) / scale), 0.0f, 0.0f,
                              static_cast<float>(width), static_cast<float>(height), UnitPixel) == Ok;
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

void bellGlyph(Graphics& graphics, float x, float y, float scale, Color ink) {
    Pen pen(ink, 1.55f * scale);
    pen.SetLineJoin(LineJoinRound);
    const PointF outline[]{{x - 6 * scale, y + 4 * scale}, {x - 4.5f * scale, y + 2 * scale},
                           {x - 4.5f * scale, y - 2 * scale}, {x + 4.5f * scale, y - 2 * scale},
                           {x + 4.5f * scale, y + 2 * scale}, {x + 6 * scale, y + 4 * scale}};
    GraphicsPath path;
    path.AddLines(outline, 3);
    path.AddArc(x - 4.5f * scale, y - 6.5f * scale, 9.0f * scale, 9.0f * scale, 180, 180);
    path.AddLines(outline + 3, 3);
    path.CloseFigure();
    graphics.DrawPath(&pen, &path);
    graphics.DrawArc(&pen, x - 2 * scale, y + 3 * scale, 4.0f * scale, 4.0f * scale, 15, 150);
}

void heartGlyph(Graphics& graphics, float x, float y, Color ink, bool saved) {
    GraphicsPath outline;
    outline.AddBezier(x, y + 7, x - 5, y + 3, x - 9, y, x - 9, y - 3);
    outline.AddBezier(x - 9, y - 3, x - 9, y - 8, x - 3, y - 9, x, y - 4);
    outline.AddBezier(x, y - 4, x + 3, y - 9, x + 9, y - 8, x + 9, y - 3);
    outline.AddBezier(x + 9, y - 3, x + 9, y, x + 5, y + 3, x, y + 7);
    outline.CloseFigure();
    if (saved) {
        SolidBrush brush(ink);
        graphics.FillPath(&brush, &outline);
    } else {
        Pen pen(ink, 1.5f);
        pen.SetLineJoin(LineJoinRound);
        graphics.DrawPath(&pen, &outline);
    }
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

std::unique_ptr<Bitmap> decodeCover(const std::vector<std::uint8_t>& bytes) {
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
    auto cover = std::make_unique<Bitmap>(extent, extent, PixelFormat32bppPARGB);
    Graphics graphics(cover.get());
    graphics.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    const int square = std::min(width, height);
    if (graphics.DrawImage(&source, Rect(0, 0, extent, extent), (width - square) / 2, (height - square) / 2,
                           square, square, UnitPixel) != Ok) return {};
    return cover;
}

void batteryGlyph(Graphics& graphics, float x, float y, int percent, Color ink) {
    GraphicsPath outline;
    roundedPath(outline, {x - 7, y - 4.5f, 12, 9}, 1.8f);
    Pen pen(ink, 1.3f);
    graphics.DrawPath(&pen, &outline);
    fill(graphics, {x + 5.7f, y - 1.5f, 1.7f, 3}, 0.7f, ink);
    fill(graphics, {x - 5, y - 2.5f, 8.0f * percent / 100, 5}, 0.8f, ink);
}

void headphonesGlyph(Graphics& graphics, float x, float y, Color ink) {
    Pen pen(ink, 1.35f);
    graphics.DrawArc(&pen, RectF(x - 5.5f, y - 6, 11, 12), 180, 180);
    graphics.DrawLine(&pen, x - 5.5f, y, x - 5.5f, y + 2.5f);
    graphics.DrawLine(&pen, x + 5.5f, y, x + 5.5f, y + 2.5f);
    fill(graphics, {x - 6, y + 0.3f, 3.5f, 5.5f}, 1.3f, ink);
    fill(graphics, {x + 2.5f, y + 0.3f, 3.5f, 5.5f}, 1.3f, ink);
}

void mouseGlyph(Graphics& graphics, float x, float y, Color ink) {
    GraphicsPath outline;
    roundedPath(outline, {x - 4.5f, y - 6.5f, 9, 13}, 4.5f);
    Pen pen(ink, 1.3f);
    graphics.DrawPath(&pen, &outline);
    graphics.DrawLine(&pen, x, y - 4.5f, x, y - 1.5f);
}

void gamepadGlyph(Graphics& graphics, float x, float y, Color ink) {
    GraphicsPath outline;
    outline.AddLine(x - 3.5f, y - 4.5f, x + 3.5f, y - 4.5f);
    outline.AddBezier(x + 3.5f, y - 4.5f, x + 5.5f, y - 4.5f, x + 6, y - 2, x + 6.5f, y + 2.5f);
    outline.AddBezier(x + 6.5f, y + 2.5f, x + 7, y + 5, x + 4.5f, y + 5, x + 3, y + 2.5f);
    outline.AddLine(x + 3, y + 2.5f, x - 3, y + 2.5f);
    outline.AddBezier(x - 3, y + 2.5f, x - 4.5f, y + 5, x - 7, y + 5, x - 6.5f, y + 2.5f);
    outline.AddBezier(x - 6.5f, y + 2.5f, x - 6, y - 2, x - 5.5f, y - 4.5f, x - 3.5f, y - 4.5f);
    outline.CloseFigure();
    Pen pen(ink, 1.15f);
    graphics.DrawPath(&pen, &outline);
    graphics.DrawLine(&pen, x - 5, y - 1, x - 1.5f, y - 1);
    graphics.DrawLine(&pen, x - 3.25f, y - 2.75f, x - 3.25f, y + 0.75f);
    SolidBrush buttons(ink);
    graphics.FillEllipse(&buttons, x + 1.5f, y - 0.75f, 1.5f, 1.5f);
    graphics.FillEllipse(&buttons, x + 3.5f, y - 2.5f, 1.5f, 1.5f);
}

void wirelessGlyph(Graphics& graphics, const WirelessBattery& battery, float x, float y, Color ink) {
    switch (battery.kind) {
    case WirelessDeviceKind::Headphones: headphonesGlyph(graphics, x, y, ink); break;
    case WirelessDeviceKind::Mouse: mouseGlyph(graphics, x, y, ink); break;
    case WirelessDeviceKind::Gamepad: gamepadGlyph(graphics, x, y, ink); break;
    case WirelessDeviceKind::Generic: batteryGlyph(graphics, x, y, battery.percent, ink); break;
    }
}

void chevron(Graphics& graphics, float x, float y, Color color, bool up, float scale = 1.0f) {
    Pen pen(color, 1.65f);
    pen.SetLineJoin(LineJoinRound);
    const float ends = up ? y + 1.5f * scale : y - 1.5f * scale;
    const float tip = up ? y - 1.5f * scale : y + 1.5f * scale;
    const PointF points[]{{x - 4 * scale, ends}, {x, tip}, {x + 4 * scale, ends}};
    graphics.DrawLines(&pen, points, static_cast<INT>(std::size(points)));
}

void edgeChevron(Graphics& graphics, float x, float y, Color color, IslandEdge edge, bool expand, float scale = 1.0f) {
    if (!isSideEdge(edge)) {
        chevron(graphics, x, y, color, (edge == IslandEdge::Bottom) == expand, scale);
        return;
    }
    const auto state = graphics.Save();
    graphics.TranslateTransform(x, y);
    graphics.RotateTransform((edge == IslandEdge::Left) == expand ? 90.0f : -90.0f);
    chevron(graphics, 0, 0, color, true, scale);
    graphics.Restore(state);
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

IslandView::IslandView() = default;
IslandView::~IslandView() = default;

HICON IslandView::icon(const WindowId& id, UINT dpi, int pixels) {
    auto& cached = icons_[id.handle];
    if (cached.id != id || cached.dpi != dpi || cached.pixels != pixels) {
        cached.icon.reset(loadWindowIcon(id, dpi, pixels));
        cached.id = id;
        cached.dpi = dpi;
        cached.pixels = pixels;
    }
    return cached.icon.get();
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
        return std::ranges::find(minimized_, item.second.id, &WindowEntry::id) == minimized_.end();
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

std::wstring_view IslandView::mediaFavoriteHint() const {
    if (!media_ || media_->service == MediaService::Other) return {};
    const auto& strings = labels();
    if (media_->favorite == MediaFavorite::Pending) return strings.favoritePending;
    if (media_->favorite == MediaFavorite::Sent) return strings.favoriteSent;
    if (media_->favorite == MediaFavorite::Unavailable) return strings.favoriteUnavailable;
    if (media_->favorite == MediaFavorite::ToggleAvailable || media_->favorite == MediaFavorite::Unknown) {
        return media_->service == MediaService::Spotify ? strings.spotifyToggleFavorite : strings.yandexToggleFavorite;
    }
    const bool saved = media_->favorite == MediaFavorite::Saved;
    if (media_->service == MediaService::Spotify) return saved ? strings.spotifyRemove : strings.spotifySave;
    return saved ? strings.yandexUnlike : strings.yandexLike;
}

bool IslandView::setBatteries(std::shared_ptr<const std::vector<WirelessBattery>> batteries) {
    if (batteries_ == batteries) return false;
    batteries_ = std::move(batteries);
    return true;
}

std::wstring IslandView::batteryHint(int index) const {
    if (!batteries_) return {};
    const auto label = [this](const WirelessBattery& battery) {
        std::wstring value = battery.name.empty() ? labels().wirelessDevice : battery.name;
        value += battery.approximate ? L" · ≈" : L" · ";
        value += std::to_wstring(battery.percent) + L"%";
        return value;
    };
    if (index >= 0) {
        return static_cast<std::size_t>(index) < batteries_->size() ? label((*batteries_)[index]) : std::wstring{};
    }
    std::wstring result;
    for (const auto& battery : *batteries_) {
        if (!result.empty()) result += L"\r\n";
        result += label(battery);
    }
    return result;
}

bool IslandView::setNotifications(std::shared_ptr<const NotificationSnapshot> snapshot) {
    if (notifications_ == snapshot) return false;
    notifications_ = std::move(snapshot);
    if (banner_) {
        const auto items = notificationItems();
        const auto current = std::ranges::find(items, banner_->key(), &AppNotification::key);
        if (current != items.end()) banner_ = *current;
        else clearBanner();
    }
    return true;
}

bool IslandView::setMutedCount(std::size_t count) {
    if (mutedCount_ == count) return false;
    mutedCount_ = count;
    return settings_.quietNotifications && (!expanded_ || (!settingsOpen_ && tab_ == IslandTab::Notifications));
}

std::wstring IslandView::notificationBellHint() const {
    std::wstring hint = labels().notificationBellHint;
    if (settings_.quietNotifications) {
        hint += L"\r\n" + std::wstring(labels().mutedNotifications) + L" " + std::to_wstring(mutedCount_);
    }
    return hint;
}

const AppNotification* IslandView::notification(int index) const {
    return index >= 0 && static_cast<std::size_t>(index) < notificationCount() ? &notifications_->items[index] : nullptr;
}

std::span<const AppNotification> IslandView::notificationItems() const {
    return notificationCount() ? std::span<const AppNotification>(notifications_->items) : std::span<const AppNotification>{};
}

const AppNotification* IslandView::replyNotification() const {
    if (!replyKey_) return nullptr;
    if (expanded_ && !settingsOpen_ && tab_ == IslandTab::Notifications) {
        const auto items = notificationItems();
        const auto item = std::ranges::find(items, *replyKey_, &AppNotification::key);
        return item != items.end() && item->reply != NotificationReply::None ? &*item : nullptr;
    }
    const auto* item = banner();
    return item && item->key() == *replyKey_ && item->reply != NotificationReply::None ? item : nullptr;
}

void IslandView::setReply(std::optional<NotificationKey> key) {
    replyKey_ = key;
    replyReady_ = false;
    replyError_ = false;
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
    const bool side = isSideEdge(edge());
    widthMotion_.settle(side ? sideCompactWidth : compactWidth);
    heightMotion_.settle(side ? sideCompactLength : compactHeight);
    geometryInitialized_ = false;
    lastAnimationFrame_ = 0;
    contourMotion_.settle(0);
    previousContourFrame_ = 0;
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

float IslandView::panelWidthForContent() const {
    if (settingsOpen_) return maxPanelWidth;

    if (isSideEdge(edge())) {
        switch (tab_) {
        case IslandTab::Windows:
            if (minimized_.empty()) return 148.0f;
            return iconsOnly() ? sideWindowIconWidth : sideWindowNamedWidth;
        case IslandTab::Audio: return 420.0f;
        case IslandTab::Media: return media_ ? 410.0f : 270.0f;
        case IslandTab::Notifications: return 450.0f;
        }
    }

    switch (tab_) {
    case IslandTab::Windows:
        return minimized_.size() > (iconsOnly() ? 7u : 1u) ? maxPanelWidth : 544.0f;
    case IslandTab::Audio:
        return levels_.size() > 1 ? maxPanelWidth : 552.0f;
    case IslandTab::Media:
        return media_ ? 570.0f : 544.0f;
    case IslandTab::Notifications:
        return notificationCount() ? 590.0f : 550.0f;
    }
    return maxPanelWidth;
}

float IslandView::settingsBodyHeight() const {
    switch (settingsDetail_) {
    case IslandSettingsDetail::Fonts: return 174;
    case IslandSettingsDetail::Language: return 78;
    case IslandSettingsDetail::AppDisplay: return 105;
    case IslandSettingsDetail::Layout: return 247;
    case IslandSettingsDetail::Overview:
        return settingsPage_ == IslandSettingsPage::Appearance ? 279.0f : 238.0f;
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

std::wstring_view IslandView::tabLabel(IslandTab tab) const {
    switch (tab) {
    case IslandTab::Windows: return labels().minimized;
    case IslandTab::Audio: return labels().sound;
    case IslandTab::Media: return labels().media;
    case IslandTab::Notifications: return labels().notifications;
    }
    return {};
}

const WindowEntry* IslandView::entry(int index) const {
    return index >= 0 && static_cast<std::size_t>(index) < minimized_.size() ? &minimized_[index] : nullptr;
}

const AudioLevel* IslandView::level(int index) const {
    return index >= 0 && static_cast<std::size_t>(index) < levels_.size() ? &levels_[index] : nullptr;
}

int IslandView::rowCount() const {
    if (tab_ == IslandTab::Media) return 0;
    if (tab_ == IslandTab::Notifications) return static_cast<int>(notificationCount());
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

void IslandView::Spring::settle(float target) {
    value = target;
    velocity = 0;
}

bool IslandView::Spring::advance(float target, float seconds, float frequency, float tolerance) {
    // Closed-form critical damping preserves velocity when the target changes between frames.
    const float offset = value - target;
    const float slope = velocity + frequency * offset;
    const float decay = std::exp(-frequency * seconds);
    const float remaining = (offset + slope * seconds) * decay;
    velocity = (velocity - frequency * slope * seconds) * decay;
    if (std::abs(remaining) <= tolerance && std::abs(velocity) <= frequency * tolerance) {
        settle(target);
        return false;
    }
    value = target + remaining;
    return true;
}

void IslandView::Spring::constrain(float minimum, float maximum) {
    const float bounded = std::clamp(value, minimum, maximum);
    if (bounded != value) settle(bounded);
}

POINT IslandView::position(const RECT& area, SIZE size) const {
    return isSideEdge(edge()) ? framePosition(area, size, settings_.horizontalAnchor(), verticalAnchor()) :
                               framePosition(area, size, horizontalAnchor(), settings_.verticalAnchor());
}

void IslandView::setMovePreview(std::optional<POINT> origin) {
    movePreview_ = origin;
    if (!origin) previewEdge_.reset();
}

bool IslandView::animateFrame(float targetWidth, float targetHeight, float targetScale,
                              float workWidth, float workHeight, bool animate) {
    const float anchor = settings_.horizontalAnchor();
    const float verticalAnchor = settings_.verticalAnchor();
    if (!geometryInitialized_ && isSideEdge(edge())) {
        widthMotion_.settle(sideCompactWidth);
        heightMotion_.settle(sideCompactLength);
    }
    if (!geometryInitialized_ || !animate) {
        scaleMotion_.settle(targetScale);
        if (!movePreview_) {
            anchorMotion_.settle(anchor);
            verticalMotion_.settle(verticalAnchor);
        }
        geometryInitialized_ = true;
    }

    const auto now = GetTickCount64();
    bool moving = false;
    if (animate) {
        const float seconds = lastAnimationFrame_ ? static_cast<float>(now - lastAnimationFrame_) / 1000 : 0;
        const bool unfolding = targetHeight > heightMotion_.value;
        const bool retracting = targetHeight < heightMotion_.value;
        const bool widthMoving = widthMotion_.advance(targetWidth, seconds, unfolding ? 32.0f : 27.0f, 0.2f);
        const bool heightMoving = heightMotion_.advance(targetHeight, seconds, retracting ? 32.0f : 27.0f, 0.2f);
        if (resizePreview_) scaleMotion_.settle(targetScale);
        const bool scaleMoving = scaleMotion_.advance(targetScale, seconds, 32, 0.0005f);
        const bool anchorMoving = !movePreview_ && anchorMotion_.advance(anchor, seconds, 27, 0.0001f);
        const bool verticalMoving = !movePreview_ && verticalMotion_.advance(verticalAnchor, seconds, 27, 0.0001f);
        moving = widthMoving || heightMoving || scaleMoving || anchorMoving || verticalMoving;
    } else {
        widthMotion_.settle(targetWidth);
        heightMotion_.settle(targetHeight);
    }

    anchorMotion_.constrain(0, 1);
    verticalMotion_.constrain(0, 1);
    scale_ = scaleMotion_.value;
    widthMotion_.constrain(1, std::max(1.0f, workWidth / scale_));
    heightMotion_.constrain(1, std::max(1.0f, workHeight / scale_));
    width_ = widthMotion_.value;
    height_ = heightMotion_.value;
    lastAnimationFrame_ = moving ? now : 0;
    return moving;
}

bool IslandView::animateContour(POINT origin, SIZE size, bool animate) {
    const auto now = GetTickCount64();
    const auto elapsed = now - previousContourFrame_;
    const bool dragging = movePreview_ || resizePreview_;
    const bool changed = origin.x != previousOrigin_.x || origin.y != previousOrigin_.y ||
                         size.cx != previousSize_.cx || size.cy != previousSize_.cy;
    if (!animate) {
        contourMotion_.settle(0);
    } else if (elapsed && previousContourFrame_) {
        const float seconds = std::min(static_cast<float>(elapsed) / 1000, 0.05f);
        float target{};
        if (dragging && changed) {
            const float dx = static_cast<float>(std::abs(origin.x - previousOrigin_.x));
            const float dy = static_cast<float>(std::abs(origin.y - previousOrigin_.y));
            const float dw = static_cast<float>(std::abs(size.cx - previousSize_.cx));
            target = std::clamp((dx - dy + dw * 0.5f) / (seconds * 3200), -0.16f, 0.16f);
        }
        contourMotion_.advance(target, seconds, 32, 0.001f);
    }
    if (elapsed) {
        previousOrigin_ = origin;
        previousSize_ = size;
        previousContourFrame_ = now;
    }
    const bool awaitingSample = dragging && changed && !elapsed;
    return animate && (awaitingSample || contourMotion_.value != 0 || contourMotion_.velocity != 0);
}

struct IslandView::FramePlacement {
    POINT origin;
    IslandEdge edge;
    bool corner;
    bool farCorner;
    float attachment;
};

IslandView::FramePlacement IslandView::placeFrame(const RECT& area, SIZE size) {
    POINT origin = framePosition(area, size, horizontalAnchor(), verticalAnchor());
    if (movePreview_) {
        const LONG travelX = std::max(0L, area.right - area.left - size.cx);
        const LONG travelY = std::max(0L, area.bottom - area.top - size.cy);
        const LONG x = std::clamp(movePreview_->x - area.left, 0L, travelX);
        const LONG y = std::clamp(movePreview_->y - area.top, 0L, travelY);
        if (travelX) anchorMotion_.settle(static_cast<float>(x) / travelX);
        if (travelY) verticalMotion_.settle(static_cast<float>(y) / travelY);
        origin = {area.left + x, area.top + y};
    }

    const std::array gaps{origin.y - area.top, area.bottom - origin.y - size.cy,
                          origin.x - area.left, area.right - origin.x - size.cx};
    if (movePreview_) {
        const auto nearest = std::ranges::min_element(gaps);
        // Keep the current attachment when two edges meet at the same distance.
        if (*nearest < gaps[static_cast<std::size_t>(dropEdge())]) {
            previewEdge_ = static_cast<IslandEdge>(nearest - gaps.begin());
        }
    }

    const auto attachedEdge = dropEdge();
    const bool joinsSide = isSideEdge(attachedEdge);
    const LONG primaryGap = gaps[static_cast<std::size_t>(attachedEdge)];
    const std::size_t alongStart = joinsSide ? 0 : 2;
    const bool farCorner = movePreview_ ? gaps[alongStart + 1] < gaps[alongStart] : settings_.edgePosition == edgePositionSteps;
    const LONG alongGap = gaps[alongStart + farCorner];
    const bool corner = movePreview_ ? std::max(primaryGap, alongGap) <= cornerSnapDistance * scale_ :
                        (settings_.edgePosition == 0 || settings_.edgePosition == edgePositionSteps) && primaryGap == 0 && alongGap == 0;
    if (corner && movePreview_) {
        anchorMotion_.settle((joinsSide ? attachedEdge == IslandEdge::Right : farCorner) ? 1.0f : 0.0f);
        verticalMotion_.settle((joinsSide ? farCorner : attachedEdge == IslandEdge::Bottom) ? 1.0f : 0.0f);
        origin = framePosition(area, size, horizontalAnchor(), verticalAnchor());
    }
    const float attachment = std::clamp(1.0f - primaryGap / (48 * scale_), 0.0f, 1.0f);
    return {origin, attachedEdge, corner, farCorner, attachment};
}

bool IslandView::draw(HWND window, const RECT& workArea, float dpiScale, bool animate, NotificationReplyEditor* replyEditor) {
    const auto& strings = labels();
    const auto& windows = minimized_;
    const float workWidth = static_cast<float>(workArea.right - workArea.left);
    const float workHeight = static_cast<float>(workArea.bottom - workArea.top);
    if (workWidth <= 0 || workHeight <= 0) return false;
    const bool side = isSideEdge(edge());
    const bool dockedAtBottom = edge() == IslandEdge::Bottom;
    const bool cornerPlacement = settings_.edgePosition == 0 || settings_.edgePosition == edgePositionSteps;
    const float verticalInset = side || cornerPlacement ? sidePadding : 0;
    const float navigationWidth = side ? sideNavigationWidth : 0;
    const int navigationItems = settingsOpen_ ? 3 : settings_.showMixer ? 7 : 6;
    const float navigationHeight = side ? sideNavigationItemSize + (navigationItems - 1) * sideNavigationPitch : 0;
    const float sidebarHeight = navigationHeight + 2 * verticalInset;
    const float headerDepth = side ? 0 : headerSpace;
    const float userScale = dpiScale * (resizePreview_ ? *resizePreview_ / 100.0f : settings_.scale());
    const bool growBanner = !expanded_ && bannerOpen_;
    const float preferredWidth = panelWidthForContent();
    const float minWidth = expanded_ ? (settingsOpen_ ? 430.0f : 384.0f) + navigationWidth :
                           growBanner ? 384.0f : side ? sideCompactWidth : compactWidth;
    const float targetScale = std::min({userScale, workHeight / (headerSpace + settingsHeight + settingsFooter + 2 * verticalInset + 8),
                                       workWidth / (minWidth + 8)});
    const float availableWidth = workWidth / targetScale - 8;
    const float availableHeight = workHeight / targetScale - 8;
    const int batteryCount = batteries_ ? static_cast<int>(batteries_->size()) : 0;
    const float mutedWidth = settings_.quietNotifications ? 22.0f : 0.0f;
    const float compactBase = compactWidth + mutedWidth;
    const float sideMediaSpace = media_ && media_->playing ? sideCompactPitch : 0;
    const float bellHeight = settings_.quietNotifications ? sideCompactPitch : sideBellHeight;
    const float sideBase = sideCompactLength + (bellHeight - sideBellHeight) + sideMediaSpace;
    const float compactTargetWidth = side ? sideCompactWidth : std::min(maxPanelWidth, compactBase + batteryCount * batteryWidth);
    const float compactTargetHeight = side ? std::min(maxPanelWidth, sideBase + batteryCount * sideCompactPitch) : compactHeight;
    const float nextWidth = std::min(availableWidth, expanded_ ? preferredWidth + navigationWidth :
                                     growBanner ? notificationBannerWidth : compactTargetWidth);
    const float bodyWidth = nextWidth - navigationWidth;
    const bool wide = bodyWidth >= 540;
    const float margin = wide ? 38.0f : 28.0f;
    const bool audio = !settingsOpen_ && tab_ == IslandTab::Audio;
    const bool media = !settingsOpen_ && tab_ == IslandTab::Media;
    const bool notifications = !settingsOpen_ && tab_ == IslandTab::Notifications;
    const auto* reply = replyNotification();
    const float replyHeight = reply ? notificationReplyHeight + (replyError_ ? notificationReplyErrorHeight : 0) : 0;
    const int replyRow = expanded_ && notifications && reply ? static_cast<int>(reply - notificationItems().data()) : -1;
    const bool windowList = !settingsOpen_ && tab_ == IslandTab::Windows;
    const bool singleColumn = side && windowList;
    const bool grid = windowList && iconsOnly();
    const bool splitMixer = audio && wide && !levels_.empty();
    const float itemHeight = grid ? (singleColumn ? sideWindowIconRowHeight : iconRowHeight) :
                                audio ? audioRowHeight : notifications ? notificationRowHeight : listRowHeight;
    const float footer = settingsOpen_ ? settingsFooter : panelPadding;

    columns_ = singleColumn ? 1 : grid ? std::clamp(static_cast<int>((bodyWidth - 2 * margin) / 66), 1, 8) :
               (windowList && wide && windows.size() > 1 ? 2 : 1);
    const float masterHeight = audio && !splitMixer && !levels_.empty() ? audioRowHeight : 0.0f;
    const float notificationHeader = notificationsHeaderHeight + (settings_.showNotifications || notificationCount() ? 25.0f : 0.0f);
    const float extraHeight = notifications ? notificationHeader + replyHeight : masterHeight;
    rowLimit_ = std::clamp(static_cast<int>((availableHeight - headerDepth - footer - extraHeight - 2 * verticalInset) / itemHeight),
                           1, grid && !singleColumn ? 3 : notifications ? 4 : 5);
    const int count = rowCount();
    const int visibleRows = std::min(count, rowLimit_);
    firstRow_ = std::clamp(firstRow_, 0, std::max(0, count - rowLimit_));
    if (replyRow >= 0) firstRow_ = std::clamp(firstRow_, replyRow - visibleRows + 1, replyRow);
    const float rowsHeight = visibleRows ? visibleRows * itemHeight : emptyHeight;
    const float bodyHeight = settingsOpen_ ? settingsBodyHeight() :
                             notifications ? notificationHeader + (visibleRows ? rowsHeight + replyHeight : 96.0f) :
                             media ? (media_ ? (media_->duration > 0 ? 168.0f : 141.0f) : emptyHeight) :
                             splitMixer ? std::max(85.0f, rowsHeight) : masterHeight + rowsHeight;
    const float panelHeight = std::max(headerDepth + bodyHeight + footer, navigationHeight) + 2 * verticalInset;
    const float nextHeight = std::min(availableHeight, expanded_ ? panelHeight :
                                      growBanner ? notificationBannerHeight + replyHeight + 2 * verticalInset : compactTargetHeight);

    const bool moving = animateFrame(nextWidth, nextHeight, targetScale, workWidth, workHeight, animate);
    if (!moving && !bannerOpen_) banner_.reset();
    const float scale = scale_;
    const float revealWidth = singleColumn ? nextWidth - 10 : std::min(nextWidth, 260.0f + navigationWidth);
    const bool showSidebar = side && expanded_ && width_ >= navigationWidth + sideCompactWidth &&
                             height_ >= navigationHeight + verticalInset;
    const bool showExpanded = expanded_ && width_ >= revealWidth &&
                              (side ? showSidebar : height_ >= headerSpace + verticalInset);
    const bool showNavigation = side ? showSidebar : showExpanded;

    SIZE size{std::max(1L, std::lround(width_ * scale)), std::max(1L, std::lround(height_ * scale))};
    auto [origin, attachedEdge, corner, farCorner, attachment] = placeFrame(workArea, size);
    const bool joinsSide = isSideEdge(attachedEdge);
    const bool contourMoving = animateContour(origin, size, animate);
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
    interactive_.clear();
    const std::unique_ptr<std::remove_pointer_t<HBITMAP>, decltype(&DeleteObject)> dib(
        CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &pixels, nullptr, 0), DeleteObject);
    const std::unique_ptr<std::remove_pointer_t<HDC>, decltype(&DeleteDC)> canvas(CreateCompatibleDC(nullptr), DeleteDC);
    if (!dib || !canvas || !pixels) return false;

    std::optional<ReplyEditorStyle> replyStyle;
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
        const float headerY = dockedAtBottom ? height_ - headerSpace : verticalInset;
        const float bodyTop = side && media ? std::max(verticalInset, (height_ - bodyHeight) / 2) :
                              (dockedAtBottom ? panelPadding : headerDepth) + verticalInset;
        const float navLeft = edge() == IslandEdge::Right ? width_ - navigationWidth : 0;
        const float bodyLeft = edge() == IslandEdge::Left ? navigationWidth : 0;
        const Box content{bodyLeft + margin, bodyTop, std::max(1.0f, width_ - navigationWidth - 2 * margin), bodyHeight};
        const FontFamily uiFont(islandFonts.front());
        const FontFamily chosenFont(islandFonts[settings_.fontIndex]);
        const FontFamily& islandFont = chosenFont.GetLastStatus() == Ok ? chosenFont : uiFont;
        const COLORREF foreground = settings_.foreground();
        const Color islandInk = foreground == CLR_INVALID ? color.ink : fromColorRef(foreground);
        const auto drawText = [&](std::wstring_view value, Box box, Color ink, float size,
                                  INT weight = FontStyleRegular, StringAlignment align = StringAlignmentNear, bool wrap = false) {
            if (!settingsOpen_ && foreground != CLR_INVALID) {
                ink = islandInk;
            }
            text(graphics, settingsOpen_ ? uiFont : islandFont, value, box, ink, size, weight, align, settings_.opacity < 70, wrap);
        };
        const auto drawNotificationText = [&](std::wstring_view value, Box box, Color ink, float size,
                                              INT weight = FontStyleRegular) {
            const Color tint = foreground == CLR_INVALID ? ink : islandInk;
            if (!drawColorText(graphics, islandFont, value, box, tint, size, weight, scale)) {
                drawText(value, box, ink, size, weight);
            }
        };
        Box hitClip{0, 0, width_, height_};
        const auto hit = [this, &hitClip](IslandHit action, Box box) {
            const float x = std::max(box.x, hitClip.x);
            const float y = std::max(box.y, hitClip.y);
            const float width = std::min(box.right(), hitClip.right()) - x;
            const float height = std::min(box.bottom(), hitClip.bottom()) - y;
            if (width > 0 && height > 0) interactive_.push_back({action, x, y, width, height});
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
                const float track = rowLimit_ * itemHeight + (notifications ? replyHeight : 0) - 10;
                const float thumb = std::max(16.0f, track * rowLimit_ / count);
                const float offset = (track - thumb) * firstRow_ / (count - rowLimit_);
                fill(graphics, {content.right() + 4, top + 5 + offset, 3, thumb}, 1.5f, color.secondary);
            }
        };

        GraphicsPath shape;
        const float stretch = contourMotion_.value;
        const float span = joinsSide ? height_ : width_;
        const float depth = joinsSide ? width_ : height_;
        const float edgeStretch = joinsSide ? 1.0f / (1.0f + stretch) - 1.0f : stretch;
        if (corner) cornerPath(shape, span, depth, edgeStretch, farCorner);
        else islandPath(shape, span, depth, attachment, edgeStretch);
        if (joinsSide) {
            const bool right = attachedEdge == IslandEdge::Right;
            Matrix rotate(0.0f, 1.0f, right ? -1.0f : 1.0f, 0.0f, right ? width_ : 0.0f, 0.0f);
            shape.Transform(&rotate);
        }
        if (attachedEdge == IslandEdge::Bottom) {
            Matrix mirror(1.0f, 0.0f, 0.0f, -1.0f, 0.0f, height_);
            shape.Transform(&mirror);
        }
        SolidBrush surface(color.surface);
        graphics.FillPath(&surface, &shape);
        graphics.SetClip(&shape);
        Pen rule(divider, 1);

        const auto notificationName = [&](const AppNotification& item) -> std::wstring_view {
            return item.source.empty() ? std::wstring_view(strings.windowsApp) : std::wstring_view(item.source);
        };
        const auto batteryPercentage = [](const WirelessBattery& battery) {
            return (battery.approximate ? L"≈" : L"") + std::to_wstring(battery.percent) + L"%";
        };
        const auto compactBell = [&](float x, float y) {
            const bool alert = notificationCount() && !settings_.quietNotifications;
            bellGlyph(graphics, x, y, 1.01f, alert ? color.accent : color.secondary);
            if (settings_.quietNotifications) {
                Pen slash(color.secondary, 1.4f);
                graphics.DrawLine(&slash, x - 6, y + 5, x + 6, y - 7);
            }
        };
        const auto dismissButton = [&](IslandHit action, const Box& box) {
            if (hover_ == action) fill(graphics, box, 12, selectedTile);
            Pen ink(color.secondary, 1.4f);
            graphics.DrawLine(&ink, box.x + 10, box.y + 10, box.x + 17, box.y + 17);
            graphics.DrawLine(&ink, box.x + 17, box.y + 10, box.x + 10, box.y + 17);
            hit(action, box);
        };
        const auto replyButton = [&](IslandHit action, const Box& box) {
            if (hover_ == action) fill(graphics, box, 12, selectedTile);
            Pen ink(color.accent, 1.5f);
            const float x = box.x + 7;
            const float y = box.y + 13;
            graphics.DrawLine(&ink, x, y, x + 5, y - 5);
            graphics.DrawLine(&ink, x, y, x + 5, y + 5);
            graphics.DrawLine(&ink, x, y, x + 8, y);
            graphics.DrawArc(&ink, x + 4, y, 10.0f, 10.0f, -90.0f, 90.0f);
            hit(action, box);
        };
        const auto drawReply = [&](const Box& card, float top) {
            const Box bar{card.x + 12, top, card.width - 24, 33};
            if (bar.width < 136 || bar.bottom() > std::min(card.bottom(), hitClip.bottom())) return;
            fill(graphics, bar, 12, color.base);
            const Box field{bar.x + 10, bar.y + 7, bar.width - 109, 20};
            const RECT bounds{std::lround(field.x * scale), std::lround(field.y * scale),
                              std::lround(field.right() * scale), std::lround(field.bottom() * scale)};
            if (bounds.left >= 0 && bounds.top >= 0 && bounds.right <= size.cx && bounds.bottom <= size.cy) {
                replyStyle = ReplyEditorStyle{bounds, islandFonts[settings_.fontIndex], std::max(1, static_cast<int>(std::lround(14 * scale))),
                                             strings.replyPlaceholder, color.base.ToCOLORREF(), islandInk.ToCOLORREF(), color.secondary.ToCOLORREF()};
                hit({IslandHit::ReplyInput}, {bar.x + 6, bar.y, field.width + 8, bar.height});
            }
            const Box send{bar.right() - 96, bar.y + 3, 69, 27};
            if (replyReady_) button({IslandHit::SendReply}, send, strings.replySend, true);
            else drawText(strings.replySend, send, color.secondary, 12, FontStyleBold, StringAlignmentCenter);
            dismissButton({IslandHit::CancelReply}, {bar.right() - 28, bar.y + 2, 27, 28});
            if (replyError_) {
                const Box status{bar.x + 3, bar.bottom() + 1, bar.width - 6, 18};
                drawText(strings.replyFailed, status, color.amber, 11);
            }
        };
        // The frame grows around its dock anchor. Offset the sidebar so its buttons stay under the pointer.
        float navigationY = verticalInset + (side ? (height_ - sidebarHeight) * verticalAnchor() : 0);
        const auto sideItem = [&] {
            const Box box{navLeft + (navigationWidth - sideNavigationItemSize) / 2, navigationY,
                          sideNavigationItemSize, sideNavigationItemSize};
            navigationY += sideNavigationPitch;
            return box;
        };
        if (!expanded_ && banner_ && width_ >= std::min(265.0f, availableWidth) && height_ >= 72 + 2 * verticalInset) {
            const auto& item = *banner_;
            const float bannerInset = 12 + verticalInset;
            const Box card{31, bannerInset, width_ - 62, height_ - 2 * bannerInset};
            const IslandHit action{IslandHit::NotificationBanner};
            fill(graphics, card, 15, hover_ == action ? color.hover : color.tile);
            bellGlyph(graphics, card.x + 21, card.y + 21, 1.02f, color.notificationInk(item.kind));
            const float x = card.x + 42;
            const bool canReply = item.reply != NotificationReply::None && !reply;
            const float labelWidth = card.width - (canReply ? 107 : 78);
            drawText(notificationName(item), {x, card.y + 8, labelWidth, 20}, color.secondary, 11);
            drawNotificationText(item.title, {x, card.y + 28, labelWidth, 24}, color.ink, 15, FontStyleBold);
            drawNotificationText(item.body, {x, card.y + 53, labelWidth, 24}, color.secondary, 12);
            if (bannerOpen_) {
                dismissButton({IslandHit::DismissNotificationBanner}, {card.right() - 34, card.y + 7, 27, 28});
                if (canReply) {
                    replyButton({IslandHit::ReplyNotificationBanner}, {card.right() - 63, card.y + 7, 27, 28});
                }
                if (reply) drawReply(card, card.y + 77);
                if (!item.appId.empty()) hit(action, card);
            }
        } else if (!showNavigation && side) {
            const float railWidth = std::min(sideCompactWidth, width_);
            const float left = edge() == IslandEdge::Right ? width_ - railWidth : 0;
            const float center = left + railWidth / 2;
            const float available = std::max(0.0f, height_ - sideBase);
            const int availableRows = static_cast<int>(available / sideCompactPitch);
            const bool overflow = !expanded_ && batteryCount > availableRows && availableRows > 0;
            const int shown = expanded_ ? 0 : std::min(batteryCount, availableRows - (overflow ? 1 : 0));
            const float railHeight = sideBase + (shown + (overflow ? 1 : 0)) * sideCompactPitch;
            const float firstY = std::max(0.0f, (height_ - railHeight) / 2) + sidePadding;
            const auto counterBox = [&](float y) { return Box{left, y + 20, railWidth, 18}; };
            if (sideMediaSpace > 0) {
                musicGlyph(graphics, center, firstY + sideIconOffset, 0.63f, color.accent);
            }
            const float bellY = firstY + sideMediaSpace;
            const Box bell{left + 5, bellY, railWidth - 10, bellHeight};
            if (hover_.kind == IslandHit::NotificationTab && !expanded_) fill(graphics, bell, 12, color.hover);
            compactBell(center, bellY + sideIconOffset);
            if (settings_.quietNotifications) {
                drawText(mutedCount_ > 99 ? L"99+" : std::to_wstring(mutedCount_), counterBox(bellY),
                         color.accent, 11, FontStyleBold, StringAlignmentCenter);
            }
            if (!expanded_) hit({IslandHit::NotificationTab}, bell);

            const float windowsY = bell.bottom();
            if (hover_.kind == IslandHit::Expand && !expanded_) {
                fill(graphics, {left + 5, windowsY, railWidth - 10, sideCompactPitch}, 11, color.hover);
            }
            const auto iconTransform = graphics.Save();
            constexpr float stackScale = 0.78f;
            graphics.TranslateTransform(center - 8.5f * stackScale, windowsY + sideIconOffset - 7.5f * stackScale);
            graphics.ScaleTransform(stackScale, stackScale);
            stackGlyph(graphics, 0, 0, color.secondary);
            graphics.Restore(iconTransform);
            drawText(std::to_wstring(windows.size()), counterBox(windowsY), color.ink, 11, FontStyleBold, StringAlignmentCenter);

            float y = windowsY + sideCompactPitch;
            for (int i = 0; i < shown; ++i) {
                const auto& battery = (*batteries_)[i];
                const IslandHit action{IslandHit::Battery, i};
                const Box cell{left + 5, y, railWidth - 10, sideCompactPitch};
                if (hover_ == action) fill(graphics, cell, 11, color.hover);
                wirelessGlyph(graphics, battery, center, y + sideIconOffset, color.batteryInk(batteryCharge(battery.percent)));
                drawText(batteryPercentage(battery), counterBox(y), color.ink, 11, FontStyleBold, StringAlignmentCenter);
                hit(action, cell);
                y += sideCompactPitch;
            }
            if (overflow) {
                button({IslandHit::BatteryOverflow}, {left + 5, y, railWidth - 10, 2 * sideIconOffset},
                       L"+" + std::to_wstring(batteryCount - shown), false);
                y += sideCompactPitch;
            }
            edgeChevron(graphics, center, y + sideIconOffset, color.secondary, edge(), true, 1.55f);
            if (!expanded_) hit({IslandHit::Expand}, {left, firstY, railWidth, railHeight - 2 * sidePadding});
        } else if (!showNavigation) {
            // Pull the row slightly toward the attached side to clear the free corner's fillet.
            const float cornerOffset = cornerPlacement ? (settings_.edgePosition == 0 ? -8.0f : 8.0f) : 0;
            const float center = width_ / 2 + cornerOffset;
            const float hitHeight = std::min(height_, compactHeight);
            const float top = dockedAtBottom ? height_ - hitHeight : 0;
            const float iconY = top + hitHeight / 2;
            const float rowY = iconY - 13;
            const float badgeWidth = expanded_ ? 0.0f : mutedWidth;
            const float bellWidth = 21;
            const float notificationWidth = bellWidth + badgeWidth;
            const bool playing = media_ && media_->playing;
            const float mediaWidth = playing ? 22.0f : 0.0f;
            const float windowsWidth = 41;
            const float arrowWidth = 22;
            const float availableBatteries = std::max(0.0f, width_ - compactBase);
            const bool showOverflow = !expanded_ && batteryCount * batteryWidth > availableBatteries &&
                                      availableBatteries >= batteryOverflowWidth;
            const int shown = expanded_ ? 0 : std::min(batteryCount, std::max(0, static_cast<int>(
                (availableBatteries - (showOverflow ? batteryOverflowWidth : 0)) / batteryWidth)));
            const float batterySpan = shown * batteryWidth + (showOverflow ? batteryOverflowWidth : 0.0f);
            const float rowWidth = notificationWidth + mediaWidth + windowsWidth + batterySpan + arrowWidth;
            const float start = center - rowWidth / 2;
            const float bellX = start + mediaWidth;
            const Box badge{bellX + notificationWidth, rowY, windowsWidth, 26};
            if (hover_.kind == IslandHit::Expand) {
                fill(graphics, badge, 13, color.hover);
            }
            const auto iconTransform = graphics.Save();
            graphics.TranslateTransform(badge.x + 3, iconY - 6);
            graphics.ScaleTransform(0.78f, 0.78f);
            stackGlyph(graphics, 0, 0, color.secondary);
            graphics.Restore(iconTransform);
            drawText(std::to_wstring(windows.size()), {badge.x + 16, rowY, windowsWidth - 16, 26}, color.ink, 13,
                     FontStyleBold, StringAlignmentCenter);
            const float batteryX = badge.right();
            edgeChevron(graphics, batteryX + batterySpan + arrowWidth / 2, iconY, color.secondary, edge(), true, 1.55f);
            if (playing) {
                musicGlyph(graphics, start + mediaWidth / 2, iconY, 0.63f, color.accent);
            }
            for (int i = 0; i < shown; ++i) {
                const auto& battery = (*batteries_)[i];
                const float x = batteryX + i * batteryWidth;
                const IslandHit action{IslandHit::Battery, i};
                const Box cell{x, rowY, batteryWidth, 26};
                if (hover_ == action) fill(graphics, cell, 12, color.hover);
                wirelessGlyph(graphics, battery, x + 10, iconY, color.batteryInk(batteryCharge(battery.percent)));
                drawText(batteryPercentage(battery), {x + 18, rowY, batteryWidth - 19, 26},
                         color.ink, 11, FontStyleBold, StringAlignmentCenter);
                hit(action, cell);
            }
            if (showOverflow) {
                const IslandHit action{IslandHit::BatteryOverflow};
                const Box cell{batteryX + shown * batteryWidth, rowY, batteryOverflowWidth, 26};
                button(action, cell, L"+" + std::to_wstring(batteryCount - shown), false);
            }
            if (!expanded_) {
                const IslandHit action{IslandHit::NotificationTab};
                const Box bell{bellX, rowY, notificationWidth, 26};
                if (hover_ == action) fill(graphics, bell, 13, color.hover);
                compactBell(bell.x + bellWidth / 2, iconY);
                if (settings_.quietNotifications) {
                    drawText(mutedCount_ > 99 ? L"99+" : std::to_wstring(mutedCount_),
                             {bell.x + bellWidth - 2, rowY, badgeWidth, 26}, color.accent, 10, FontStyleBold, StringAlignmentCenter);
                }
                hit(action, bell);
                hit({IslandHit::Expand}, {start, top, rowWidth, hitHeight});
            }
        } else if (settingsOpen_) {
            if (!side) {
                gearGlyph(graphics, content.x + 9, headerY + 24, color.accent);
                drawText(strings.settings, {content.x + 24, headerY + 8, content.width - 122, 30}, color.ink, 14, FontStyleBold);
            }
        } else {
            const std::array actions{IslandHit{IslandHit::Tab, static_cast<int>(IslandTab::Windows)},
                                     IslandHit{IslandHit::Tab, static_cast<int>(IslandTab::Audio)},
                                     IslandHit{IslandHit::Tab, static_cast<int>(IslandTab::Media)}};
            const std::array chipWidths{158.0f, 86.0f, 96.0f};
            const std::array iconCutoffs{138.0f, 71.0f, 76.0f};
            const float naturalWidth = settings_.showMixer ? 350.0f : 259.0f;
            const float fit = std::clamp((content.width - 139) / naturalWidth, 0.0f, 1.0f);
            float x = content.x;
            for (std::size_t index = 0; index < actions.size(); ++index) {
                if (index == 1 && !settings_.showMixer) continue;
                const bool selected = actions[index].index == static_cast<int>(tab_);
                const Box chip = side ? sideItem() : Box{x, headerY + 9, chipWidths[index] * fit, 29};
                const bool icons = side || chip.width >= iconCutoffs[index];
                if (selected || hover_ == actions[index]) {
                    fill(graphics, chip, 15, selected ? selectedTile : color.hover);
                }
                const Color ink = selected ? color.ink : color.secondary;
                if (icons) {
                    const float centerX = chip.x + chip.width / 2;
                    if (index == 1) {
                        speakerGlyph(graphics, side ? centerX - 7 : chip.x + 11, chip.y + 7, ink);
                    } else if (index == 0) {
                        stackGlyph(graphics, side ? centerX - 8.5f : chip.x + 9, chip.y + 7, ink);
                    } else {
                        musicGlyph(graphics, side ? centerX - 2 : chip.x + 14, chip.y + 14, 0.61f,
                                   media_ && media_->playing ? color.accent : ink);
                    }
                }
                if (!side) {
                    const bool showCount = index == 0 && chip.width >= 119;
                    const bool centered = !icons && !showCount;
                    const float labelX = chip.x + (icons ? 31 : 2);
                    drawText(tabLabel(static_cast<IslandTab>(actions[index].index)),
                             {labelX, chip.y, chip.right() - labelX - (showCount ? 27 : 2), chip.height},
                             ink, centered ? 12.0f : 13.0f, FontStyleBold, centered ? StringAlignmentCenter : StringAlignmentNear);
                    if (showCount) {
                        const Color counter = settings_.autoMinimize ? color.secondary : color.amber;
                        drawText(std::to_wstring(minimized_.size()), {chip.right() - 26, chip.y, 22, chip.height},
                                 counter, 11, FontStyleBold, StringAlignmentCenter);
                    }
                }
                hit(actions[index], chip);
                x = chip.right() + 5 * fit;
            }
        }

        if (showNavigation) {
            const auto expandedControl = [&](float offset) {
                return side ? sideItem() : Box{content.right() - offset, headerY + 9, 28, 29};
            };
            if (!settingsOpen_) {
                const Box bell = expandedControl(127);
                const bool selected = tab_ == IslandTab::Notifications;
                const IslandHit action{IslandHit::NotificationTab};
                if (selected || hover_ == action) fill(graphics, bell, 13, selected ? selectedTile : color.hover);
                const float bellX = bell.x + bell.width / 2;
                bellGlyph(graphics, bellX, bell.y + 13, 1.02f, selected ? color.ink : color.secondary);
                if (settings_.quietNotifications) {
                    Pen slash(color.secondary, 1.5f);
                    graphics.DrawLine(&slash, bellX - 8, bell.y + 22, bellX + 8, bell.y + 7);
                } else if (notificationCount()) {
                    fill(graphics, {bellX + 6, bell.y + 3, 5, 5}, 2.5f, color.accent);
                }
                hit(action, bell);
            }
            const Box pin = expandedControl(94);
            if (pinned_ || hover_.kind == IslandHit::PanelPin) {
                fill(graphics, pin, 13, pinned_ ? selectedTile : color.hover);
            }
            lockGlyph(graphics, pin.x + pin.width / 2, pin.y + 13, pinned_ ? color.accent : color.secondary, pinned_);
            hit({IslandHit::PanelPin}, pin);

            const Box gear = expandedControl(61);
            if (settingsOpen_ || hover_.kind == IslandHit::Gear) {
                fill(graphics, gear, 13, selectedTile);
            }
            gearGlyph(graphics, gear.x + gear.width / 2, gear.y + 15, settingsOpen_ ? color.accent : color.secondary);
            hit({IslandHit::Gear}, gear);
            const Box close = expandedControl(28);
            if (hover_.kind == IslandHit::Collapse) {
                fill(graphics, close, 13, color.hover);
            }
            edgeChevron(graphics, close.x + close.width / 2, close.y + 15, color.secondary, edge(), false);
            hit({IslandHit::Collapse}, close);
            if (side) {
                const float dividerX = edge() == IslandEdge::Left ? navigationWidth : navLeft;
                graphics.DrawLine(&rule, dividerX, verticalInset, dividerX, height_ - verticalInset);
                hitClip = {bodyLeft, 0, width_ - navigationWidth, height_};
                graphics.SetClip(hitClip.rect(), CombineModeIntersect);
            } else {
                const float dividerY = dockedAtBottom ? headerY + headerSpace - headerHeight : headerY + headerHeight;
                graphics.DrawLine(&rule, content.x, dividerY, content.right(), dividerY);
                if (dockedAtBottom) {
                    hitClip.height = std::max(0.0f, dividerY);
                    graphics.SetClip(hitClip.rect(), CombineModeIntersect);
                }
            }
        }

        if (showExpanded && windowList) {
            if (windows.empty()) {
                drawText(strings.noMinimized, content, color.secondary, 13, FontStyleRegular, StringAlignmentCenter, singleColumn);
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
                    const float tileSize = singleColumn ? 44.0f : 52.0f;
                    const float tileWidth = std::max(1.0f, std::min(tileSize, cellWidth));
                    const Box box{center - tileWidth / 2, y + 3, tileWidth, tileSize};
                    fill(graphics, box, singleColumn ? 13.0f : 16.0f, active ? selectedTile : color.tile);
                    const float extent = singleColumn ? 30.0f : 34.0f;
                    windowIcon(graphics, icon(item.id, std::lround(dpiScale * 96), std::lround(extent * scale)),
                               center - extent / 2, box.y + (box.height - extent) / 2, extent, scale, color.secondary);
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
                fill(graphics, row, prominent ? 18.0f : 11.0f, color.tile);
                const float labelHeight = prominent ? 39.0f : 24.0f;
                const float percentWidth = prominent ? 65.0f : 46.0f;
                drawText(level.label, {row.x + 13, row.y + 2, row.width - percentWidth - 26, labelHeight},
                         color.ink, 13, index == 0 ? FontStyleBold : FontStyleRegular);
                drawText(std::to_wstring(level.percent) + L"%", {row.right() - percentWidth - 12, row.y + 2, percentWidth, labelHeight},
                         color.accent, prominent ? 21.0f : 12.0f, FontStyleBold, StringAlignmentFar);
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
                const Box card{center - width / 2, content.y + (side ? 1.5f : 3.0f), width, content.height - 3};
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
                const std::wstring_view title = track.title.empty() ? std::wstring_view(strings.untitledTrack) : std::wstring_view(track.title);
                const bool hasFavorite = track.service != MediaService::Other && !track.title.empty();
                const float labelWidth = card.right() - labelX - (hasFavorite ? 52 : 15);
                const float titleY = cover.y + (track.artist.empty() ? 16.0f : 5.0f);
                drawText(title, {labelX, titleY, labelWidth, 29}, color.ink, 17, FontStyleBold);
                drawText(track.artist, {labelX, titleY + 27, labelWidth, 24}, color.secondary, 13);
                if (hasFavorite) {
                    const Box favorite{card.right() - 47, card.y + 13, 34, 34};
                    const IslandHit action{IslandHit::MediaFavorite};
                    const bool saved = track.favorite == MediaFavorite::Saved;
                    const bool muted = track.favorite == MediaFavorite::Pending || track.favorite == MediaFavorite::Unavailable;
                    if (hover_ == action) fill(graphics, favorite, 17, color.hover);
                    const bool emphasized = saved || track.favorite == MediaFavorite::Sent;
                    heartGlyph(graphics, favorite.x + favorite.width / 2, favorite.y + favorite.height / 2 + 1,
                               muted ? color.border : emphasized ? color.accent : color.secondary, saved);
                    hit(action, favorite);
                }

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
        } else if (showExpanded && notifications) {
            const auto state = settings_.showNotifications && notifications_ ? notifications_->status : NotificationStatus::Off;
            const float listTop = bodyTop + notificationHeader;
            drawText(strings.notifications, {content.x + 4, bodyTop, content.width - 122, 29}, color.ink, 15, FontStyleBold);
            if (settings_.showNotifications && state != NotificationStatus::Requesting) {
                button({IslandHit::DisableNotifications}, {content.right() - 105, bodyTop, 105, 29},
                       strings.disableNotifications, false);
            }
            if (!settings_.showNotifications && visibleRows) {
                button({IslandHit::EnableNotifications}, {content.right() - 150, bodyTop, 150, 29},
                       strings.enableNotifications, false);
            }
            if (settings_.showNotifications || visibleRows) {
                if (settings_.quietNotifications) {
                    const auto status = std::wstring(strings.quietNotifications) + L" · " + strings.mutedNotifications +
                                        L" " + std::to_wstring(mutedCount_);
                    drawText(status, {content.x + 4, bodyTop + 28, content.width - (visibleRows ? 130 : 8), 24},
                             color.accent, 12, FontStyleBold);
                }
                if (visibleRows) {
                    button({IslandHit::ClearNotifications}, {content.right() - 122, bodyTop + 28, 122, 26},
                           strings.clearNotifications, false);
                }
            }

            if (visibleRows) {
                float y = listTop;
                for (int row = 0; row < visibleRows; ++row) {
                    const int index = firstRow_ + row;
                    const auto& item = notifications_->items[index];
                    const IslandHit action{IslandHit::NotificationRow, index};
                    const bool replying = index == replyRow;
                    const float rowHeight = notificationRowHeight + (replying ? replyHeight : 0);
                    const Box card{content.x, y, content.width, rowHeight - 6};
                    y += rowHeight;
                    fill(graphics, card, 13, hover_ == action ? color.hover : color.tile);
                    bellGlyph(graphics, card.x + 20, card.y + 30, 0.86f, color.notificationInk(item.kind));
                    const float x = card.x + 37;
                    const Box dismiss{card.right() - 34, card.y + 18, 27, 28};
                    dismissButton({IslandHit::DismissNotification, index}, dismiss);
                    float replyWidth = 0;
                    if (!reply && item.reply != NotificationReply::None && card.width >= 290) {
                        replyWidth = 77;
                        button({IslandHit::ReplyNotification, index}, {card.right() - 111, card.y + 18, 75, 28},
                               strings.replyLabel, true);
                    } else if (!reply && item.reply != NotificationReply::None) {
                        replyWidth = 29;
                        replyButton({IslandHit::ReplyNotification, index}, {card.right() - 63, card.y + 18, 27, 28});
                    }
                    const float width = card.width - 80 - replyWidth;
                    const float sourceY = card.y + (item.title.empty() ? 22 : 4);
                    drawText(notificationName(item), {x, sourceY, width, 18}, color.secondary, 11);
                    drawNotificationText(item.title, {x, card.y + 21, width, 22}, color.ink, 14, FontStyleBold);
                    drawNotificationText(item.body, {x, card.y + 42, width, 19}, color.secondary, 12);
                    if (replying) drawReply(card, card.y + 65);
                    if (!item.appId.empty()) hit(action, card);
                }
                scrollIndicator(listTop);
            } else {
                const wchar_t* message = strings.notificationsOff;
                switch (state) {
                case NotificationStatus::Off:
                case NotificationStatus::PermissionRequired: break;
                case NotificationStatus::Denied: message = strings.notificationsDenied; break;
                case NotificationStatus::Unavailable: message = strings.notificationsUnavailable; break;
                case NotificationStatus::Requesting: message = strings.notificationsRequesting; break;
                case NotificationStatus::Loading: message = strings.notificationsLoading; break;
                case NotificationStatus::Ready: message = strings.notificationsEmpty; break;
                }
                const bool canRequest = state == NotificationStatus::Off || state == NotificationStatus::PermissionRequired ||
                                        state == NotificationStatus::Denied || state == NotificationStatus::Unavailable;
                const Box textBox{content.x + 8, listTop + 1, content.width - 16, canRequest ? 47.0f : 71.0f};
                drawText(message, textBox, color.secondary, 13, FontStyleRegular, StringAlignmentCenter, true);
                if (canRequest) {
                    const Box action{content.x + (content.width - 164) / 2, listTop + 48, 164, 32};
                    const bool denied = state == NotificationStatus::Denied;
                    fill(graphics, action, 16, color.tile);
                    button({denied ? IslandHit::NotificationSettings : IslandHit::EnableNotifications}, action,
                           denied ? strings.windowsSettings : strings.enableNotifications, false);
                }
            }
        } else if (showExpanded && settingsOpen_) {
            const float x = content.x;
            const float right = content.right();
            const float formTop = bodyTop + 44;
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
            } else if (settingsDetail_ == IslandSettingsDetail::Layout) {
                choicesHeader(strings.layout);
                const Box moveRow{x, formTop, content.width, 58};
                const IslandHit move{IslandHit::MoveIsland};
                fill(graphics, moveRow, 13, movePreview_ || hover_ == move ? color.hover : color.tile);
                SolidBrush dots(color.accent);
                for (int row = 0; row < 3; ++row) {
                    for (int column = 0; column < 2; ++column) {
                        graphics.FillEllipse(&dots, x + 17 + 5.0f * column, formTop + 22 + 5.0f * row, 2.5f, 2.5f);
                    }
                }
                drawText(strings.moveIsland, {x + 40, formTop + 7, content.width - 52, 22}, color.ink, 14, FontStyleBold);
                drawText(strings.moveIslandHint, {x + 40, formTop + 30, content.width - 52, 20}, color.secondary, 12);
                hit(move, moveRow);

                const Box resizeRow{x, formTop + 68, content.width, 58};
                const bool gripOnLeft = settings_.horizontalAnchor() > 0.5f;
                const IslandHit resize{IslandHit::ResizeIsland, gripOnLeft ? -1 : 1};
                const Box grip{gripOnLeft ? x + 8 : right - 46, resizeRow.y + 9, 38, 40};
                fill(graphics, resizeRow, 13, color.tile);
                fill(graphics, grip, 9, resizePreview_ || hover_ == resize ? color.hover : color.base);
                const float gx = grip.x + grip.width / 2;
                const float gy = grip.y + grip.height / 2;
                Pen arrows(color.accent, 1.4f);
                graphics.DrawLine(&arrows, gx - 9, gy, gx + 9, gy);
                for (const float direction : {-1.0f, 1.0f}) {
                    graphics.DrawLine(&arrows, gx + direction * 9, gy, gx + direction * 5, gy - 4);
                    graphics.DrawLine(&arrows, gx + direction * 9, gy, gx + direction * 5, gy + 4);
                }
                const float labelX = gripOnLeft ? grip.right() + 10 : x + 13;
                const float labelRight = gripOnLeft ? right - 13 : grip.x - 10;
                drawText(strings.resizeIsland, {labelX, resizeRow.y + 7, labelRight - labelX - 56, 22},
                         color.ink, 14, FontStyleBold);
                drawText(std::to_wstring(resizePreview_.value_or(settings_.scalePercent)) + L"%",
                         {labelRight - 50, resizeRow.y + 7, 50, 22}, color.accent, 12, FontStyleBold, StringAlignmentFar);
                drawText(strings.resizeIslandHint, {labelX, resizeRow.y + 30, labelRight - labelX, 20}, color.secondary, 12);
                hit(resize, grip);
                drawText(strings.monitorDisplay, {x + 3, formTop + 135, content.width - 6, 22},
                         color.ink, 13, FontStyleBold);
                segments(IslandHit::MonitorMode, formTop + 159, strings.monitorModes, settings_.showAllMonitors ? 1 : 0);
            } else {
                segments(IslandHit::SettingsPage, bodyTop, strings.settingsPages, static_cast<int>(settingsPage_));
                if (settingsPage_ == IslandSettingsPage::Appearance) {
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
                    settingsLink(IslandSettingsDetail::Layout, formTop + 196, strings.layout,
                                 strings.monitorModes[settings_.showAllMonitors ? 1 : 0]);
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

    const HGDIOBJ previous = SelectObject(canvas.get(), dib.get());
    if (!previous || previous == HGDI_ERROR) {
        interactive_.clear();
        return false;
    }
    if (replyEditor && replyStyle) {
        replyEditor->paint(canvas.get(), *replyStyle);
        GdiFlush();
        // GDI's EDIT paint updates RGB only; its background is opaque in the layered bitmap.
        const auto& bounds = replyStyle->bounds;
        auto* argb = static_cast<std::uint32_t*>(pixels);
        for (LONG y = bounds.top; y < bounds.bottom; ++y) {
            for (LONG x = bounds.left; x < bounds.right; ++x) argb[y * size.cx + x] |= 0xff000000;
        }
    }
    const BOOL displayed = UpdateLayeredWindow(window, nullptr, &origin, &size, canvas.get(), &source, 0, &blending, ULW_ALPHA);
    SelectObject(canvas.get(), previous);
    if (!displayed) interactive_.clear();
    return displayed && (moving || contourMoving);
}
