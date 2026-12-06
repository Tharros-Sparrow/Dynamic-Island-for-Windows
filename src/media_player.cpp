#include "media_player.h"

#include "media_control_abi.h"
#include "media_favorites.h"

#include <asyncinfo.h>
#include <objidl.h>
#include <roapi.h>
#include <shcore.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <utility>

namespace {

using namespace media_abi;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

constexpr INT64 ticksPerMillisecond = 10'000;
constexpr std::size_t maxCoverBytes = 4 * 1024 * 1024;

struct ReleaseInterface {
    void operator()(IUnknown* value) const { value->Release(); }
};

template<class T>
using ComPtr = std::unique_ptr<T, ReleaseInterface>;

template<class T>
bool waitForResult(AsyncOperation<T>& operation, T& result, std::stop_token stop) {
    IAsyncInfo* raw{};
    if (FAILED(operation.QueryInterface(IID_PPV_ARGS(&raw)))) {
        return false;
    }
    const ComPtr<IAsyncInfo> info(raw);
    const auto deadline = Clock::now() + 1200ms;
    AsyncStatus status{};
    do {
        if (FAILED(info->get_Status(&status))) return false;
        if (status == AsyncStatus::Completed) return SUCCEEDED(operation.GetResults(&result));
        if (status != AsyncStatus::Started) return false;
        std::this_thread::sleep_for(15ms);
    } while (!stop.stop_requested() && Clock::now() < deadline);
    info->Cancel();
    return false;
}

template<class T>
ComPtr<T> asyncObject(AsyncOperation<T*>* rawOperation, std::stop_token stop) {
    const ComPtr<AsyncOperation<T*>> operation(rawOperation);
    T* output{};
    if (operation) waitForResult(*operation, output, stop);
    return ComPtr<T>(output);
}

ComPtr<Manager> connect(std::stop_token stop) {
    constexpr wchar_t name[] = L"Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager";
    HSTRING_HEADER header{};
    HSTRING className{};
    ManagerStatics* raw{};
    if (FAILED(WindowsCreateStringReference(name, static_cast<UINT32>(std::size(name) - 1), &header, &className)) ||
        FAILED(RoGetActivationFactory(className, managerStaticsId, reinterpret_cast<void**>(&raw)))) {
        return {};
    }
    const ComPtr<ManagerStatics> factory(raw);
    AsyncOperation<Manager*>* request{};
    factory->RequestAsync(&request);
    return asyncObject(request, stop);
}

struct ActiveSession {
    ComPtr<Session> session;
    ComPtr<PlaybackInfo> playback;
    PlaybackStatus status{};
};

ActiveSession inspectSession(Session* raw) {
    ActiveSession result{ComPtr<Session>(raw), {}, PlaybackStatus::Closed};
    PlaybackInfo* info{};
    if (raw && SUCCEEDED(raw->GetPlaybackInfo(&info)) && info) {
        result.playback.reset(info);
        info->get_PlaybackStatus(&result.status);
    }
    return result;
}

ActiveSession activeSession(Manager& manager, bool& connected) {
    Session* current{};
    connected = SUCCEEDED(manager.GetCurrentSession(&current));
    auto active = inspectSession(current);
    if (!connected) return {};
    if (active.status == PlaybackStatus::Playing) {
        return active;
    }
    Sessions* raw{};
    if (SUCCEEDED(manager.GetSessions(&raw)) && raw) {
        const ComPtr<Sessions> sessions(raw);
        UINT32 size{};
        sessions->get_Size(&size);
        for (UINT32 index = 0; index < size; ++index) {
            Session* next{};
            if (FAILED(sessions->GetAt(index, &next))) continue;
            auto candidate = inspectSession(next);
            if (candidate.status == PlaybackStatus::Playing) return candidate;
            if (!active.session && candidate.status == PlaybackStatus::Paused) active = std::move(candidate);
        }
    }
    if (active.status == PlaybackStatus::Closed) return {};
    return active;
}

std::wstring readText(Properties& properties, HRESULT (STDMETHODCALLTYPE Properties::*get)(HSTRING*)) {
    HSTRING value{};
    (properties.*get)(&value);
    UINT32 length{};
    const auto* text = WindowsGetStringRawBuffer(value, &length);
    std::wstring result = text ? std::wstring(text, std::min<UINT32>(length, 1024)) : std::wstring{};
    WindowsDeleteString(value);
    return result;
}

MediaService sourceService(Session& session) {
    HSTRING id{};
    session.get_SourceAppUserModelId(&id);
    UINT32 length{};
    const wchar_t* text = WindowsGetStringRawBuffer(id, &length);
    const auto service = text ? mediaService(std::wstring_view(text, length)) : MediaService::Other;
    WindowsDeleteString(id);
    return service;
}

std::shared_ptr<const std::vector<std::uint8_t>> readCover(Properties& properties, std::stop_token stop) {
    StreamReference* reference{};
    if (FAILED(properties.get_Thumbnail(&reference)) || !reference) return {};
    const ComPtr<StreamReference> thumbnail(reference);
    AsyncOperation<IInspectable*>* operation{};
    thumbnail->OpenReadAsync(&operation);
    auto randomStream = asyncObject(operation, stop);
    IStream* raw{};
    if (!randomStream || FAILED(CreateStreamOverRandomAccessStream(randomStream.get(), IID_PPV_ARGS(&raw)))) return {};
    const ComPtr<IStream> stream(raw);
    STATSTG stat{};
    if (FAILED(stream->Stat(&stat, STATFLAG_NONAME)) || stat.cbSize.QuadPart == 0 || stat.cbSize.QuadPart > maxCoverBytes) return {};
    const ULONG size = static_cast<ULONG>(stat.cbSize.QuadPart);
    auto bytes = std::make_shared<std::vector<std::uint8_t>>(size);
    ULONG read{};
    if (FAILED(stream->Read(bytes->data(), size, &read)) || read != size) return {};
    return bytes;
}

struct PlaybackState {
    INT64 start{}, end{}, minimum{}, maximum{};
    bool canToggle{};
};

PlaybackState readPlayback(const ActiveSession& active, MediaTrack& track) {
    track.playing = active.status == PlaybackStatus::Playing;
    track.canPrevious = track.canPlayPause = track.canNext = track.canSeek = false;
    track.position = track.duration = 0;
    PlaybackState state;
    Controls* raw{};
    if (active.playback && SUCCEEDED(active.playback->get_Controls(&raw)) && raw) {
        const ComPtr<Controls> controls(raw);
        const auto enabled = [&](HRESULT (STDMETHODCALLTYPE Controls::*get)(BOOLEAN*)) {
            BOOLEAN value{};
            return SUCCEEDED((controls.get()->*get)(&value)) && value;
        };
        track.canPrevious = enabled(&Controls::get_IsPreviousEnabled);
        track.canNext = enabled(&Controls::get_IsNextEnabled);
        track.canSeek = enabled(&Controls::get_IsPlaybackPositionEnabled);
        state.canToggle = enabled(&Controls::get_IsPlayPauseToggleEnabled);
        track.canPlayPause = state.canToggle ||
                             enabled(track.playing ? &Controls::get_IsPauseEnabled : &Controls::get_IsPlayEnabled);
    }

    Timeline* timelineRaw{};
    active.session->GetTimelineProperties(&timelineRaw);
    const ComPtr<Timeline> timeline(timelineRaw);
    Duration start{}, end{}, position{}, minimum{}, maximum{};
    if (!timeline || FAILED(timeline->get_StartTime(&start)) || FAILED(timeline->get_EndTime(&end)) ||
        FAILED(timeline->get_Position(&position)) || start.ticks < 0 || end.ticks <= start.ticks) {
        track.canSeek = false;
        return state;
    }
    timeline->get_MinSeekTime(&minimum);
    timeline->get_MaxSeekTime(&maximum);
    state.start = state.minimum = start.ticks;
    state.end = state.maximum = end.ticks;
    if (maximum.ticks > minimum.ticks) {
        state.minimum = std::clamp(minimum.ticks, state.start, state.end);
        state.maximum = std::clamp(maximum.ticks, state.minimum, state.end);
    }
    track.canSeek = track.canSeek && state.maximum > state.minimum;
    track.duration = (state.end - state.start) / ticksPerMillisecond;
    double value = static_cast<double>(position.ticks);
    DateTime updated{};
    if (track.playing && SUCCEEDED(timeline->get_LastUpdatedTime(&updated)) && updated.ticks > 0) {
        double rate = 1.0;
        DoubleReference* rawRate{};
        if (active.playback && SUCCEEDED(active.playback->get_PlaybackRate(&rawRate)) && rawRate) {
            const ComPtr<DoubleReference> playbackRate(rawRate);
            double reported{};
            if (SUCCEEDED(playbackRate->get_Value(&reported)) && std::isfinite(reported)) rate = reported;
        }
        FILETIME systemTime{};
        GetSystemTimeAsFileTime(&systemTime);
        ULARGE_INTEGER now{};
        now.LowPart = systemTime.dwLowDateTime;
        now.HighPart = systemTime.dwHighDateTime;
        const double elapsed = std::max(0.0, static_cast<double>(now.QuadPart) - static_cast<double>(updated.ticks));
        value += elapsed * rate;
    }
    track.position = static_cast<std::int64_t>(std::clamp((value - static_cast<double>(state.start)) / ticksPerMillisecond,
                                                         0.0, static_cast<double>(track.duration)));
    return state;
}

struct Request { MediaCommand action; std::uint64_t revision; int value; HWND initiator; };

bool execute(const ActiveSession& active, const MediaTrack& track, const PlaybackState& state,
             const Request& request, std::stop_token stop) {
    if (request.revision != track.revision || stop.stop_requested()) return false;
    AsyncOperation<BOOLEAN>* raw{};
    switch (request.action) {
    case MediaCommand::Previous: if (track.canPrevious) active.session->TrySkipPreviousAsync(&raw); break;
    case MediaCommand::Next: if (track.canNext) active.session->TrySkipNextAsync(&raw); break;
    case MediaCommand::PlayPause:
        if (track.canPlayPause) {
            if (state.canToggle) active.session->TryTogglePlayPauseAsync(&raw);
            else if (track.playing) active.session->TryPauseAsync(&raw);
            else active.session->TryPlayAsync(&raw);
        }
        break;
    case MediaCommand::Seek:
        if (track.canSeek) {
            const double fraction = static_cast<double>(std::clamp(request.value, 0, mediaSeekSteps)) / mediaSeekSteps;
            const auto time = fraction == 1.0 ? state.end :
                state.start + static_cast<INT64>(static_cast<double>(state.end - state.start) * fraction);
            active.session->TryChangePlaybackPositionAsync(std::clamp(time, state.minimum, state.maximum), &raw);
        }
        break;
    case MediaCommand::SetFavorite: return false;
    }
    const ComPtr<AsyncOperation<BOOLEAN>> operation(raw);
    BOOLEAN success{};
    return operation && waitForResult(*operation, success, stop) && success;
}

struct Runtime {
    HRESULT initialized = RoInitialize(RO_INIT_MULTITHREADED);
    ~Runtime() { if (SUCCEEDED(initialized)) RoUninitialize(); }
};

} // namespace

struct MediaPlayer::State {
    mutable std::mutex mutex;
    std::condition_variable wake;
    std::deque<Request> requests;
    bool watchingFavorites{};
    std::atomic_bool transferringFocus{};
    std::shared_ptr<const MediaTrack> snapshot;
    std::jthread worker{[this](std::stop_token stop) { run(stop); }};

    ~State() {
        worker.request_stop();
        wake.notify_all();
    }

    void publish(const MediaTrack* track) {
        const std::lock_guard lock(mutex);
        if (!track) {
            snapshot.reset();
        } else if (!snapshot || *track != *snapshot) {
            snapshot = std::make_shared<MediaTrack>(*track);
        }
    }

    void run(std::stop_token stop) {
        const Runtime runtime;
        if (FAILED(runtime.initialized)) return;

        ComPtr<Manager> manager;
        ComPtr<IUnknown> sessionIdentity;
        MediaTrack track;
        std::wstring album;
        INT32 trackNumber{};
        std::uint64_t revision{};
        auto nextMetadata = Clock::time_point::min();
        auto nextCover = Clock::time_point::min();
        auto nextFavorite = Clock::time_point::min();
        auto favoriteDeadline = Clock::time_point::min();
        std::optional<bool> expectedFavorite;
        bool wasWatchingFavorites = false;

        while (!stop.stop_requested()) {
            if (!manager) manager = connect(stop);
            bool connected = false;
            auto active = manager ? activeSession(*manager, connected) : ActiveSession{};
            if (!connected) manager.reset();
            const auto now = Clock::now();
            auto interval = manager ? 350ms : 5000ms;
            std::deque<Request> pending;
            bool watchFavorites{};
            {
                const std::lock_guard lock(mutex);
                pending.swap(requests);
                watchFavorites = watchingFavorites;
            }
            if (watchFavorites && !wasWatchingFavorites) nextFavorite = now;
            wasWatchingFavorites = watchFavorites;
            if (!active.session) {
                sessionIdentity.reset();
                publish(nullptr);
            } else {
                IUnknown* rawIdentity{};
                active.session->QueryInterface(IID_PPV_ARGS(&rawIdentity));
                ComPtr<IUnknown> identity(rawIdentity);
                if (!identity || identity.get() != sessionIdentity.get()) {
                    sessionIdentity = std::move(identity);
                    track = {};
                    track.revision = ++revision;
                    track.service = sourceService(*active.session);
                    album.clear();
                    trackNumber = 0;
                    nextMetadata = nextCover = nextFavorite = now;
                    expectedFavorite.reset();
                }

                ComPtr<Properties> props;
                if (now >= nextMetadata || !pending.empty()) {
                    AsyncOperation<Properties*>* operation{};
                    active.session->TryGetMediaPropertiesAsync(&operation);
                    props = asyncObject(operation, stop);
                    nextMetadata = now + 800ms;
                    if (props) {
                        auto title = readText(*props, &Properties::get_Title);
                        auto artist = readText(*props, &Properties::get_Artist);
                        if (artist.empty()) artist = readText(*props, &Properties::get_Subtitle);
                        auto albumTitle = readText(*props, &Properties::get_AlbumTitle);
                        INT32 number{};
                        props->get_TrackNumber(&number);
                        if (title != track.title || artist != track.artist || albumTitle != album || number != trackNumber) {
                            track.title = std::move(title);
                            track.artist = std::move(artist);
                            album = std::move(albumTitle);
                            trackNumber = number;
                            track.revision = ++revision;
                            track.cover.reset();
                            track.favorite = MediaFavorite::Unknown;
                            expectedFavorite.reset();
                            nextCover = nextFavorite = now;
                        }
                    }
                }

                const auto range = readPlayback(active, track);
                publish(&track);
                bool changedTrack = false;
                for (const auto& request : pending) {
                    if (request.action == MediaCommand::SetFavorite) {
                        if (request.revision != track.revision || favoriteBusy(track.favorite) || track.service == MediaService::Other) continue;
                        const bool save = request.value != 0;
                        track.favorite = props ? inspectMediaFavorite(track, save, stop) : MediaFavorite::Unavailable;
                        if (track.favorite == MediaFavorite::ToggleAvailable && track.service == MediaService::Spotify) {
                            AsyncOperation<Properties*>* operation{};
                            active.session->TryGetMediaPropertiesAsync(&operation);
                            const auto current = asyncObject(operation, stop);
                            auto artist = current ? readText(*current, &Properties::get_Artist) : std::wstring{};
                            if (current && artist.empty()) artist = readText(*current, &Properties::get_Subtitle);
                            const bool sent = current && readText(*current, &Properties::get_Title) == track.title && artist == track.artist &&
                                sendSpotifyFavoriteShortcut(track, request.initiator, transferringFocus, stop);
                            track.favorite = sent ? MediaFavorite::Sent : MediaFavorite::Unavailable;
                        }
                        nextFavorite = Clock::now() + (track.favorite == MediaFavorite::Sent ? 1200ms : 400ms);
                        if (track.favorite == MediaFavorite::Pending) {
                            expectedFavorite = save;
                            favoriteDeadline = Clock::now() + 3s;
                        }
                        publish(&track);
                        continue;
                    }
                    if (execute(active, track, range, request, stop)) {
                        interval = 0ms;
                        if (request.action == MediaCommand::Previous || request.action == MediaCommand::Next) {
                            nextMetadata = now;
                            changedTrack = true;
                            break;
                        }
                    }
                }
                if (!changedTrack && track.service != MediaService::Other && !track.title.empty() &&
                    (watchFavorites || favoriteBusy(track.favorite)) && Clock::now() >= nextFavorite) {
                    const auto observed = inspectMediaFavorite(track, std::nullopt, stop);
                    const auto desired = expectedFavorite.value_or(false) ? MediaFavorite::Saved : MediaFavorite::NotSaved;
                    if (!expectedFavorite || observed == desired || Clock::now() >= favoriteDeadline) {
                        track.favorite = observed;
                        expectedFavorite.reset();
                        publish(&track);
                    }
                    nextFavorite = Clock::now() + (expectedFavorite ? 400ms : 2500ms);
                }
                if (props && !changedTrack && !track.cover && now >= nextCover && !stop.stop_requested()) {
                    track.cover = readCover(*props, stop);
                    nextCover = now + 8s;
                    if (track.cover) publish(&track);
                }
            }

            std::unique_lock lock(mutex);
            wake.wait_for(lock, interval, [&] { return stop.stop_requested() || !requests.empty() || watchingFavorites != watchFavorites; });
        }
    }
};

MediaPlayer::MediaPlayer() : state_(std::make_unique<State>()) {}
MediaPlayer::~MediaPlayer() = default;

std::shared_ptr<const MediaTrack> MediaPlayer::track() const {
    const std::lock_guard lock(state_->mutex);
    return state_->snapshot;
}

void MediaPlayer::watchFavorites(bool watch) {
    const std::lock_guard lock(state_->mutex);
    if (state_->watchingFavorites == watch) return;
    state_->watchingFavorites = watch;
    state_->wake.notify_one();
}

bool MediaPlayer::transferringFavoriteFocus() const { return state_->transferringFocus.load(); }

void MediaPlayer::control(MediaCommand action, std::uint64_t revision, int value, HWND initiator) {
    const std::lock_guard lock(state_->mutex);
    if (!state_->snapshot || revision != state_->snapshot->revision || state_->requests.size() >= 16) return;
    state_->requests.push_back({action, revision, value, initiator});
    state_->wake.notify_one();
}
