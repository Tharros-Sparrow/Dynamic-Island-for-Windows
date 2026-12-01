#pragma once

#include <inspectable.h>
#include <winstring.h>

// MinGW does not ship Windows.Media.Control. These vtable prefixes match the Windows SDK's WinRT IDL.
namespace media_abi {

template<class T>
struct AsyncOperation : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE put_Completed(IUnknown*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Completed(IUnknown**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetResults(T*) = 0;
};

struct DoubleReference : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Value(double*) = 0;
};

struct StreamReference : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE OpenReadAsync(AsyncOperation<IInspectable*>**) = 0;
};

struct Properties : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Title(HSTRING*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Subtitle(HSTRING*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AlbumArtist(HSTRING*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Artist(HSTRING*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AlbumTitle(HSTRING*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_TrackNumber(INT32*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Genres(IInspectable**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AlbumTrackCount(INT32*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_PlaybackType(IInspectable**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Thumbnail(StreamReference**) = 0;
};

struct Controls : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_IsPlayEnabled(BOOLEAN*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsPauseEnabled(BOOLEAN*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsStopEnabled(BOOLEAN*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsRecordEnabled(BOOLEAN*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsFastForwardEnabled(BOOLEAN*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsRewindEnabled(BOOLEAN*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsNextEnabled(BOOLEAN*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsPreviousEnabled(BOOLEAN*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsChannelUpEnabled(BOOLEAN*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsChannelDownEnabled(BOOLEAN*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsPlayPauseToggleEnabled(BOOLEAN*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsShuffleEnabled(BOOLEAN*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsRepeatEnabled(BOOLEAN*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsPlaybackRateEnabled(BOOLEAN*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_IsPlaybackPositionEnabled(BOOLEAN*) = 0;
};

enum class PlaybackStatus : INT32 { Closed, Opened, Changing, Stopped, Playing, Paused };

struct PlaybackInfo : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Controls(Controls**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_PlaybackStatus(PlaybackStatus*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_PlaybackType(IInspectable**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_AutoRepeatMode(IInspectable**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_PlaybackRate(DoubleReference**) = 0;
};

struct Duration { INT64 ticks; };
struct DateTime { INT64 ticks; };

struct Timeline : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_StartTime(Duration*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_EndTime(Duration*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_MinSeekTime(Duration*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_MaxSeekTime(Duration*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Position(Duration*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_LastUpdatedTime(DateTime*) = 0;
};

struct Session : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_SourceAppUserModelId(HSTRING*) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryGetMediaPropertiesAsync(AsyncOperation<Properties*>**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetTimelineProperties(Timeline**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPlaybackInfo(PlaybackInfo**) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryPlayAsync(AsyncOperation<BOOLEAN>**) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryPauseAsync(AsyncOperation<BOOLEAN>**) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryStopAsync(AsyncOperation<BOOLEAN>**) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryRecordAsync(AsyncOperation<BOOLEAN>**) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryFastForwardAsync(AsyncOperation<BOOLEAN>**) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryRewindAsync(AsyncOperation<BOOLEAN>**) = 0;
    virtual HRESULT STDMETHODCALLTYPE TrySkipNextAsync(AsyncOperation<BOOLEAN>**) = 0;
    virtual HRESULT STDMETHODCALLTYPE TrySkipPreviousAsync(AsyncOperation<BOOLEAN>**) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryChangeChannelUpAsync(AsyncOperation<BOOLEAN>**) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryChangeChannelDownAsync(AsyncOperation<BOOLEAN>**) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryTogglePlayPauseAsync(AsyncOperation<BOOLEAN>**) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryChangeAutoRepeatModeAsync(INT32, AsyncOperation<BOOLEAN>**) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryChangePlaybackRateAsync(double, AsyncOperation<BOOLEAN>**) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryChangeShuffleActiveAsync(BOOLEAN, AsyncOperation<BOOLEAN>**) = 0;
    virtual HRESULT STDMETHODCALLTYPE TryChangePlaybackPositionAsync(INT64, AsyncOperation<BOOLEAN>**) = 0;
};

struct Sessions : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetAt(UINT32, Session**) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Size(UINT32*) = 0;
};

struct Manager : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE GetCurrentSession(Session**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetSessions(Sessions**) = 0;
};

struct ManagerStatics : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE RequestAsync(AsyncOperation<Manager*>**) = 0;
};

inline constexpr GUID managerStaticsId{0x2050c4ee, 0x11a0, 0x57de, {0xae, 0xd7, 0xc9, 0x7c, 0x70, 0x33, 0x82, 0x45}};

} // namespace media_abi
