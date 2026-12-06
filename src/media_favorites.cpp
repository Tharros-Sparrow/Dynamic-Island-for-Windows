#include "media_favorites.h"

#include <windows.h>
#include <oleacc.h>
#include <oleauto.h>
#include <uiautomationclient.h>

#include <array>
#include <chrono>
#include <span>
#include <thread>
#include <utility>

namespace {

struct Release {
    void operator()(IUnknown* value) const { value->Release(); }
};

template<class T>
using ComPtr = std::unique_ptr<T, Release>;

std::wstring lower(std::wstring_view value) {
    if (value.empty()) return {};
    std::wstring result(value.size(), L'\0');
    const int size = static_cast<int>(value.size());
    if (!LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, value.data(), size, result.data(), size, nullptr, nullptr, 0)) {
        return std::wstring(value);
    }
    return result;
}

bool matches(std::wstring_view value, std::span<const std::wstring_view> names) {
    for (const auto name : names) {
        if (CompareStringOrdinal(value.data(), static_cast<int>(value.size()), name.data(),
                                 static_cast<int>(name.size()), TRUE) == CSTR_EQUAL) return true;
    }
    return false;
}

constexpr std::array<std::wstring_view, 7> addNames{
    L"Add to Liked Songs", L"Save to your Liked Songs", L"Добавить в любимые треки",
    L"Add to favorites", L"Добавить в избранное", L"Поставить лайк", L"Like this track"
};
constexpr std::array<std::wstring_view, 7> removeNames{
    L"Remove from Liked Songs", L"Remove from your Liked Songs", L"Удалить из любимых треков",
    L"Remove from favorites", L"Убрать из избранного", L"Убрать лайк", L"Unlike"
};
constexpr std::array<std::wstring_view, 4> spotifyLibraryAdd{
    L"Add to Your Library", L"Save to your library", L"Добавить в медиатеку", L"Добавить в плейлист «Любимые треки»"
};
constexpr std::array<std::wstring_view, 4> spotifyLibraryRemove{
    L"Remove from your library", L"Удалить из медиатеки", L"Remove from 'Liked Songs'", L"Удалить из плейлиста «Любимые треки»"
};
constexpr std::array<std::wstring_view, 3> toggleNames{L"Нравится", L"Мне нравится", L"Like"};
constexpr std::array<std::wstring_view, 6> previousNames{
    L"Previous", L"Previous track", L"Previous song", L"Предыдущий трек", L"Предыдущая песня", L"Предыдущий"
};
constexpr std::array<std::wstring_view, 6> nextNames{
    L"Next", L"Next track", L"Next song", L"Следующий трек", L"Следующая песня", L"Следующий"
};

ComPtr<IUIAutomationCondition> byText(IUIAutomation& automation, PROPERTYID property, std::wstring_view text) {
    VARIANT value{};
    value.vt = VT_BSTR;
    value.bstrVal = SysAllocStringLen(text.data(), static_cast<UINT>(text.size()));
    IUIAutomationCondition* raw{};
    if (value.bstrVal) automation.CreatePropertyConditionEx(property, value, PropertyConditionFlags_IgnoreCase, &raw);
    VariantClear(&value);
    return ComPtr<IUIAutomationCondition>(raw);
}

ComPtr<IUIAutomationCondition> byName(IUIAutomation& automation, std::wstring_view name) {
    return byText(automation, UIA_NamePropertyId, name);
}

ComPtr<IUIAutomationCondition> anyName(IUIAutomation& automation, std::span<const std::wstring_view> names) {
    std::vector<ComPtr<IUIAutomationCondition>> conditions;
    std::vector<IUIAutomationCondition*> raw;
    for (const auto name : names) {
        auto condition = byName(automation, name);
        if (!condition) return {};
        raw.push_back(condition.get());
        conditions.push_back(std::move(condition));
    }
    IUIAutomationCondition* result{};
    automation.CreateOrConditionFromNativeArray(raw.data(), static_cast<int>(raw.size()), &result);
    return ComPtr<IUIAutomationCondition>(result);
}

ComPtr<IUIAutomationElement> find(IUIAutomationElement& scope, IUIAutomationCondition& condition) {
    IUIAutomationElement* raw{};
    scope.FindFirst(TreeScope_Descendants, &condition, &raw);
    return ComPtr<IUIAutomationElement>(raw);
}

template<class T>
ComPtr<T> pattern(IUIAutomationElement& button, PATTERNID id) {
    T* raw{};
    button.GetCurrentPatternAs(id, __uuidof(T), reinterpret_cast<void**>(&raw));
    return ComPtr<T>(raw);
}

struct FavoriteButton {
    ComPtr<IUIAutomationElement> element;
    MediaFavorite state{MediaFavorite::Unavailable};
};

std::wstring elementName(IUIAutomationElement& element) {
    BSTR raw{};
    element.get_CurrentName(&raw);
    std::wstring name = raw ? std::wstring(raw, SysStringLen(raw)) : std::wstring{};
    SysFreeString(raw);
    return name;
}

MediaFavorite buttonState(IUIAutomationElement& button, MediaService service, bool knownToggle) {
    const auto name = elementName(button);
    if (matches(name, addNames)) return MediaFavorite::NotSaved;
    if (matches(name, removeNames)) return MediaFavorite::Saved;
    if (service == MediaService::Spotify) {
        if (matches(name, spotifyLibraryAdd)) return MediaFavorite::NotSaved;
        if (matches(name, spotifyLibraryRemove)) return MediaFavorite::Saved;
        return MediaFavorite::Unavailable;
    }
    if (service != MediaService::YandexMusic || !(knownToggle || matches(name, toggleNames))) return MediaFavorite::Unavailable;
    ToggleState state{};
    if (const auto toggle = pattern<IUIAutomationTogglePattern>(button, UIA_TogglePatternId);
        toggle && SUCCEEDED(toggle->get_CurrentToggleState(&state)) && state != ToggleState_Indeterminate) {
        return state == ToggleState_On ? MediaFavorite::Saved : MediaFavorite::NotSaved;
    }
    DWORD stateBits{};
    if (const auto legacy = pattern<IUIAutomationLegacyIAccessiblePattern>(button, UIA_LegacyIAccessiblePatternId);
        legacy && SUCCEEDED(legacy->get_CurrentState(&stateBits))) {
        if (stateBits & (STATE_SYSTEM_PRESSED | STATE_SYSTEM_CHECKED)) return MediaFavorite::Saved;
        DWORD role{};
        if (SUCCEEDED(legacy->get_CurrentRole(&role)) && role == ROLE_SYSTEM_CHECKBUTTON) return MediaFavorite::NotSaved;
    }
    return knownToggle && pattern<IUIAutomationInvokePattern>(button, UIA_InvokePatternId) ?
        MediaFavorite::ToggleAvailable : MediaFavorite::Unavailable;
}

FavoriteButton favoriteIn(IUIAutomationElement& region, IUIAutomationCondition& condition, MediaService service, bool knownToggle = false) {
    IUIAutomationElementArray* raw{};
    region.FindAll(TreeScope_Descendants, &condition, &raw);
    const ComPtr<IUIAutomationElementArray> controls(raw);
    int count{};
    if (!controls || FAILED(controls->get_Length(&count)) || count != 1) return {};
    IUIAutomationElement* button{};
    controls->GetElement(0, &button);
    FavoriteButton result{ComPtr<IUIAutomationElement>(button)};
    BOOL enabled{};
    CONTROLTYPEID type{};
    if (!button || FAILED(button->get_CurrentControlType(&type)) ||
        (type != UIA_ButtonControlTypeId && type != UIA_CheckBoxControlTypeId) ||
        FAILED(button->get_CurrentIsEnabled(&enabled)) || !enabled) return {};
    result.state = buttonState(*button, service, knownToggle);
    return result;
}

FavoriteButton nowPlayingFavorite(IUIAutomation& automation, HWND window, const MediaTrack& track, std::stop_token stop) {
    IUIAutomationElement* raw{};
    automation.ElementFromHandle(window, &raw);
    const ComPtr<IUIAutomationElement> root(raw);
    if (!root || stop.stop_requested()) return {};
    if (track.service == MediaService::YandexMusic) {
        // The Microsoft Store client has stable AutomationIds and does not name its heart button.
        const auto titleId = byText(automation, UIA_AutomationIdPropertyId, L"TitleButton");
        const auto likeId = byText(automation, UIA_AutomationIdPropertyId, L"LikeButton");
        if (titleId && likeId) {
            if (const auto titleButton = find(*root, *titleId);
                titleButton && lower(elementName(*titleButton)) == lower(track.title)) {
                if (auto result = favoriteIn(*root, *likeId, track.service, true); result.element) return result;
            }
        }
    }
    const auto title = byName(automation, track.title);
    std::vector<std::wstring_view> names(addNames.begin(), addNames.end());
    names.insert(names.end(), removeNames.begin(), removeNames.end());
    if (track.service == MediaService::YandexMusic) {
        names.insert(names.end(), toggleNames.begin(), toggleNames.end());
    } else {
        names.insert(names.end(), spotifyLibraryAdd.begin(), spotifyLibraryAdd.end());
        names.insert(names.end(), spotifyLibraryRemove.begin(), spotifyLibraryRemove.end());
    }
    const auto favorite = anyName(automation, names);
    if (!title || !favorite) return {};

    if (track.service == MediaService::Spotify && !track.artist.empty()) {
        const auto english = L"Now playing: " + track.title + L" by " + track.artist;
        const auto russian = L"Сейчас играет: " + track.title + L" (" + track.artist + L")";
        const std::array<std::wstring_view, 2> trackLandmarks{english, russian};
        if (const auto landmark = anyName(automation, trackLandmarks)) {
            if (const auto region = find(*root, *landmark)) {
                if (auto result = favoriteIn(*region, *favorite, track.service); result.element) return result;
            }
        }
    }
    const std::array<std::wstring_view, 2> playerNames = track.service == MediaService::Spotify ?
        std::array<std::wstring_view, 2>{L"Now playing bar", L"Панель «Сейчас играет»"} :
        std::array<std::wstring_view, 2>{L"Player", L"Плеер"};
    if (const auto landmark = anyName(automation, playerNames)) {
        if (const auto region = find(*root, *landmark); region && find(*region, *title)) {
            if (auto result = favoriteIn(*region, *favorite, track.service); result.element) return result;
        }
    }

    // Some releases expose no player landmark. Require the title and both transport buttons in the same subtree.
    const auto previous = anyName(automation, previousNames);
    const auto next = anyName(automation, nextNames);
    if (!previous || !next || stop.stop_requested()) return {};
    auto scope = find(*root, *next);
    IUIAutomationTreeWalker* walkerRaw{};
    automation.get_ControlViewWalker(&walkerRaw);
    const ComPtr<IUIAutomationTreeWalker> walker(walkerRaw);
    for (int depth = 0; walker && scope && depth < 6 && !stop.stop_requested(); ++depth) {
        IUIAutomationElement* parent{};
        walker->GetParentElement(scope.get(), &parent);
        scope.reset(parent);
        BOOL entireWindow{};
        if (!scope || FAILED(automation.CompareElements(scope.get(), root.get(), &entireWindow)) || entireWindow) break;
        if (!find(*scope, *previous) || !find(*scope, *title)) continue;
        if (auto result = favoriteIn(*scope, *favorite, track.service); result.element) return result;
    }
    return {};
}

std::wstring executablePath(HWND window) {
    DWORD pid{};
    GetWindowThreadProcessId(window, &pid);
    const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return {};
    std::array<wchar_t, 32768> path{};
    DWORD size = static_cast<DWORD>(path.size());
    const bool success = QueryFullProcessImageNameW(process, 0, path.data(), &size) != FALSE;
    CloseHandle(process);
    if (!success) return {};
    return lower(std::wstring_view(path.data(), size));
}

std::wstring_view executableName(std::wstring_view path) {
    return path.substr(path.find_last_of(L"\\/") + 1);
}

bool matchesPlayer(std::wstring_view path, MediaService service) {
    const auto name = executableName(path);
    if (service == MediaService::Spotify) return name == L"spotify.exe";
    if (service != MediaService::YandexMusic) return false;
    if (name == L"y.music.exe") return path.find(L"\\windowsapps\\a025c540.yandex.music_") != path.npos;
    return name == L"yandexmusic.exe" || name == L"yandex music.exe" || name == L"yandex.music.exe" ||
           name == L"yandex-music.exe" || name == L"яндекс музыка.exe" || name == L"яндекс.музыка.exe";
}

struct PlayerWindows {
    MediaService service;
    std::vector<HWND> candidates;
};

struct HostedPlayer {
    MediaService service;
    bool found{};
};

BOOL CALLBACK findHostedPlayer(HWND window, LPARAM parameter) {
    auto& player = *reinterpret_cast<HostedPlayer*>(parameter);
    player.found = matchesPlayer(executablePath(window), player.service);
    return !player.found;
}

BOOL CALLBACK collectPlayerWindows(HWND window, LPARAM parameter) {
    if (!IsWindowVisible(window) || GetWindow(window, GW_OWNER)) return TRUE;
    auto& result = *reinterpret_cast<PlayerWindows*>(parameter);
    const auto executable = executablePath(window);
    bool matches = matchesPlayer(executable, result.service);
    if (!matches && executableName(executable) == L"applicationframehost.exe") {
        HostedPlayer hosted{result.service};
        EnumChildWindows(window, findHostedPlayer, reinterpret_cast<LPARAM>(&hosted));
        matches = hosted.found;
    }
    if (matches) result.candidates.push_back(window);
    return result.candidates.size() < 4;
}

HWND spotifyShortcutWindow(const PlayerWindows& windows, const MediaTrack& track) {
    if (track.service != MediaService::Spotify || track.title.empty()) return nullptr;
    const auto title = lower(track.title);
    HWND only{};
    HWND matching{};
    bool genericTitle{};
    unsigned count{};
    for (const auto window : windows.candidates) {
        std::array<wchar_t, 1024> text{};
        const int length = GetWindowTextW(window, text.data(), static_cast<int>(text.size()));
        if (!length || !IsWindowEnabled(window) || IsHungAppWindow(window)) continue;
        ++count;
        only = window;
        const auto windowTitle = lower(std::wstring_view(text.data(), length));
        genericTitle = windowTitle == L"spotify" || windowTitle == L"spotify premium" || windowTitle == L"spotify free";
        if (windowTitle.find(title) != std::wstring::npos) {
            if (matching) return nullptr;
            matching = window;
        }
    }
    return matching ? matching : count == 1 && genericTitle ? only : nullptr;
}

bool modifiersReleased() {
    for (const int key : {VK_SHIFT, VK_CONTROL, VK_MENU, VK_LWIN, VK_RWIN}) {
        if (GetAsyncKeyState(key) < 0) return false;
    }
    return true;
}

INPUT keyInput(WORD key, DWORD flags = 0) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = key;
    input.ki.dwFlags = flags;
    return input;
}

MediaFavorite apply(FavoriteButton& favorite, std::optional<bool> save) {
    const bool unknown = favorite.state == MediaFavorite::ToggleAvailable;
    if (!save || favorite.state == MediaFavorite::Unavailable ||
        (!unknown && (favorite.state == MediaFavorite::Saved) == *save)) return favorite.state;
    const auto sent = unknown ? MediaFavorite::Sent : MediaFavorite::Pending;
    auto& button = *favorite.element;
    if (const auto invoke = pattern<IUIAutomationInvokePattern>(button, UIA_InvokePatternId)) {
        return SUCCEEDED(invoke->Invoke()) ? sent : MediaFavorite::Unavailable;
    }
    if (const auto toggle = pattern<IUIAutomationTogglePattern>(button, UIA_TogglePatternId)) {
        return SUCCEEDED(toggle->Toggle()) ? sent : MediaFavorite::Unavailable;
    }
    if (const auto legacy = pattern<IUIAutomationLegacyIAccessiblePattern>(button, UIA_LegacyIAccessiblePatternId)) {
        return SUCCEEDED(legacy->DoDefaultAction()) ? sent : MediaFavorite::Unavailable;
    }
    return MediaFavorite::Unavailable;
}

} // namespace

MediaService mediaService(std::wstring_view source) {
    const auto id = lower(source);
    if (id == L"spotify" || id.find(L"spotify.exe") != std::wstring::npos ||
        id.starts_with(L"spotifyab.spotifymusic_") || id == L"com.spotify.client") return MediaService::Spotify;
    constexpr std::array<std::wstring_view, 6> yandexIds{
        L"yandexmusic", L"yandex.music", L"yandex.desktop.music", L"yandex-music", L"yandex music", L"яндекс музыка"
    };
    for (const auto name : yandexIds) if (id.find(name) != std::wstring::npos) return MediaService::YandexMusic;
    return MediaService::Other;
}

MediaFavorite inspectMediaFavorite(const MediaTrack& track, std::optional<bool> save, std::stop_token stop) {
    if (track.service == MediaService::Other || track.title.empty() || stop.stop_requested()) return MediaFavorite::Unavailable;
    PlayerWindows windows{track.service, {}};
    EnumWindows(collectPlayerWindows, reinterpret_cast<LPARAM>(&windows));
    if (windows.candidates.empty()) return MediaFavorite::Unavailable;
    // Use the newer automation object to keep inaccessible players from delaying media controls.
    constexpr GUID automationClass{0xe22ad333, 0xb25f, 0x460c, {0x83, 0xd0, 0x05, 0x81, 0x10, 0x73, 0x95, 0xc9}};
    IUIAutomation2* raw{};
    CoCreateInstance(automationClass, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&raw));
    const ComPtr<IUIAutomation2> automation(raw);
    if (automation) {
        automation->put_ConnectionTimeout(250);
        automation->put_TransactionTimeout(500);
        for (const auto window : windows.candidates) {
            if (auto button = nowPlayingFavorite(*automation, window, track, stop);
                button.element && button.state != MediaFavorite::Unavailable && !stop.stop_requested()) return apply(button, save);
        }
    }
    return !stop.stop_requested() && spotifyShortcutWindow(windows, track) ? MediaFavorite::ToggleAvailable : MediaFavorite::Unavailable;
}

bool sendSpotifyFavoriteShortcut(const MediaTrack& track, HWND initiator, std::atomic_bool& transferring, std::stop_token stop) {
    using namespace std::chrono_literals;
    if (!initiator || GetForegroundWindow() != initiator || !modifiersReleased() || stop.stop_requested()) return false;
    PlayerWindows windows{MediaService::Spotify, {}};
    EnumWindows(collectPlayerWindows, reinterpret_cast<LPARAM>(&windows));
    const HWND target = spotifyShortcutWindow(windows, track);
    if (!target || GetForegroundWindow() != initiator) return false;

    struct Transfer {
        std::atomic_bool& active;
        explicit Transfer(std::atomic_bool& state) : active(state) { active = true; }
        ~Transfer() { active = false; }
    } transfer(transferring);
    const bool minimized = IsIconic(target) != FALSE;
    if (minimized) ShowWindowAsync(target, SW_RESTORE);
    SetForegroundWindow(target);
    for (int attempt = 0; attempt < 15 && !stop.stop_requested(); ++attempt) {
        const HWND active = GetForegroundWindow();
        if (active == target && !IsIconic(target)) break;
        if (active != initiator && active != target) return false;
        std::this_thread::sleep_for(10ms);
    }

    UINT sent{};
    std::array keys{keyInput(VK_MENU), keyInput(VK_SHIFT), keyInput('B'), keyInput('B', KEYEVENTF_KEYUP),
                    keyInput(VK_SHIFT, KEYEVENTF_KEYUP), keyInput(VK_MENU, KEYEVENTF_KEYUP)};
    if (!stop.stop_requested() && GetForegroundWindow() == target && !IsIconic(target) && modifiersReleased()) {
        sent = SendInput(static_cast<UINT>(keys.size()), keys.data(), sizeof(INPUT));
        if (sent && sent != keys.size()) {
            SendInput(3, keys.data() + 3, sizeof(INPUT));
        }
    }
    LASTINPUTINFO after{sizeof(after), 0};
    const bool trackedInput = GetLastInputInfo(&after) != FALSE;
    if (sent) std::this_thread::sleep_for(100ms);
    LASTINPUTINFO current{sizeof(current), 0};
    if (trackedInput && GetLastInputInfo(&current) && current.dwTime == after.dwTime && GetForegroundWindow() == target) {
        SetForegroundWindow(initiator);
        if (minimized) ShowWindowAsync(target, SW_SHOWMINNOACTIVE);
    }
    return sent == keys.size();
}
