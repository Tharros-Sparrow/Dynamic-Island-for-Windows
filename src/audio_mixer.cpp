#include "audio_mixer.h"

#include <windows.h>
#include <audiopolicy.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <unordered_map>

namespace {

struct ReleaseInterface {
    void operator()(IUnknown* value) const { value->Release(); }
};

template<class Interface>
using ComPtr = std::unique_ptr<Interface, ReleaseInterface>;

struct FreeString {
    void operator()(wchar_t* value) const { CoTaskMemFree(value); }
};

std::wstring executablePath(DWORD process) {
    const HANDLE handle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process);
    if (!handle) {
        return {};
    }
    std::wstring path(1024, L'\0');
    DWORD length = static_cast<DWORD>(path.size());
    const BOOL read = QueryFullProcessImageNameW(handle, 0, path.data(), &length);
    CloseHandle(handle);
    path.resize(read ? length : 0);
    return path;
}

struct ApplicationName {
    std::wstring key;
    std::wstring label;
};

ApplicationName identifyApplication(IAudioSessionControl2& session, std::unordered_map<DWORD, std::wstring>& paths,
                                    const InterfaceText& labels) {
    if (session.IsSystemSoundsSession() == S_OK) {
        return {L"system", labels.systemSounds};
    }

    DWORD process{};
    session.GetProcessId(&process);
    auto [path, inserted] = paths.try_emplace(process);
    if (inserted) {
        path->second = executablePath(process);
    }
    std::wstring key = path->second;
    if (!key.empty()) {
        CharLowerBuffW(key.data(), static_cast<DWORD>(key.size()));
    } else if (process) {
        key = L"pid:" + std::to_wstring(process);
    } else {
        wchar_t* identifier{};
        session.GetSessionInstanceIdentifier(&identifier);
        const std::unique_ptr<wchar_t, FreeString> value(identifier);
        if (!value) {
            return {};
        }
        key = L"session:" + std::wstring(value.get());
    }

    wchar_t* displayName{};
    session.GetDisplayName(&displayName);
    const std::unique_ptr<wchar_t, FreeString> name(displayName);
    if (name && *name != L'\0' && *name != L'@') {
        return {std::move(key), name.get()};
    }
    if (!path->second.empty()) {
        std::wstring label = path->second.substr(path->second.find_last_of(L"\\/") + 1);
        if (label.size() > 4 && _wcsicmp(label.c_str() + label.size() - 4, L".exe") == 0) {
            label.resize(label.size() - 4);
        }
        return {std::move(key), std::move(label)};
    }
    return {std::move(key), process ? labels.appPrefix + std::to_wstring(process) : labels.unnamedSession};
}

int percentage(float scalar) {
    return static_cast<int>(std::lround(std::clamp(scalar, 0.0f, 1.0f) * 100.0f));
}

} // namespace

struct AudioMixer::State {
    struct Group {
        std::wstring label;
        int percent{};
        std::vector<ComPtr<ISimpleAudioVolume>> volumes;
    };

    ComPtr<IMMDeviceEnumerator> enumerator;
    std::wstring deviceId;
    ComPtr<IAudioEndpointVolume> endpoint;
    ComPtr<IAudioSessionManager2> sessions;
    std::map<std::wstring, Group, std::less<>> groups;
};

AudioMixer::AudioMixer() : state_(std::make_unique<State>()) {}
AudioMixer::~AudioMixer() = default;

void AudioMixer::refresh(Language language) {
    const auto& labels = interfaceText(language);
    auto& state = *state_;
    levels_.clear();
    state.groups.clear();
    if (!state.enumerator) {
        IMMDeviceEnumerator* enumerator{};
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&enumerator)))) {
            return;
        }
        state.enumerator.reset(enumerator);
    }

    IMMDevice* output{};
    if (FAILED(state.enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, &output))) {
        state.deviceId.clear();
        state.endpoint.reset();
        state.sessions.reset();
        return;
    }
    const ComPtr<IMMDevice> device(output);
    wchar_t* identifier{};
    if (FAILED(device->GetId(&identifier))) {
        return;
    }
    const std::unique_ptr<wchar_t, FreeString> deviceId(identifier);
    if (state.deviceId != deviceId.get()) {
        state.deviceId = deviceId.get();
        state.endpoint.reset();
        state.sessions.reset();
    }

    if (!state.endpoint) {
        IAudioEndpointVolume* endpoint{};
        if (SUCCEEDED(device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&endpoint)))) {
            state.endpoint.reset(endpoint);
        }
    }
    float level{};
    if (state.endpoint && SUCCEEDED(state.endpoint->GetMasterVolumeLevelScalar(&level))) {
        BOOL muted = FALSE;
        state.endpoint->GetMute(&muted);
        levels_.push_back({{}, labels.masterVolume, muted ? 0 : percentage(level)});
    } else {
        state.endpoint.reset();
        return;
    }

    if (!state.sessions) {
        IAudioSessionManager2* sessions{};
        if (SUCCEEDED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&sessions)))) {
            state.sessions.reset(sessions);
        }
    }
    IAudioSessionEnumerator* enumerator{};
    if (!state.sessions || FAILED(state.sessions->GetSessionEnumerator(&enumerator))) {
        state.sessions.reset();
        return;
    }
    const ComPtr<IAudioSessionEnumerator> sessions(enumerator);
    int count{};
    if (FAILED(sessions->GetCount(&count))) {
        return;
    }

    std::unordered_map<DWORD, std::wstring> paths;
    for (int index = 0; index < count; ++index) {
        IAudioSessionControl* session{};
        if (FAILED(sessions->GetSession(index, &session))) {
            continue;
        }
        const ComPtr<IAudioSessionControl> control(session);
        AudioSessionState status{};
        if (FAILED(control->GetState(&status)) || status == AudioSessionStateExpired) {
            continue;
        }

        IAudioSessionControl2* details{};
        ISimpleAudioVolume* volume{};
        if (FAILED(control->QueryInterface(IID_PPV_ARGS(&details)))) {
            continue;
        }
        const ComPtr<IAudioSessionControl2> sessionDetails(details);
        if (FAILED(control->QueryInterface(IID_PPV_ARGS(&volume)))) {
            continue;
        }
        ComPtr<ISimpleAudioVolume> simpleVolume(volume);
        float scalar{};
        if (FAILED(simpleVolume->GetMasterVolume(&scalar))) {
            continue;
        }
        auto identity = identifyApplication(*sessionDetails, paths, labels);
        if (identity.key.empty()) {
            continue;
        }
        BOOL muted = FALSE;
        simpleVolume->GetMute(&muted);
        auto& group = state.groups[identity.key];
        if (group.volumes.empty()) {
            group.label = std::move(identity.label);
        }
        group.percent = std::max(group.percent, muted ? 0 : percentage(scalar));
        group.volumes.push_back(std::move(simpleVolume));
    }

    for (const auto& [key, group] : state.groups) {
        levels_.push_back({key, group.label, group.percent});
    }
    std::stable_sort(levels_.begin() + 1, levels_.end(), [](const AudioLevel& a, const AudioLevel& b) {
        return CompareStringOrdinal(a.label.c_str(), -1, b.label.c_str(), -1, TRUE) == CSTR_LESS_THAN;
    });
}

bool AudioMixer::setVolume(std::wstring_view key, int percent) {
    percent = std::clamp(percent, 0, 100);
    const float level = percent / 100.0f;
    bool changed = false;
    if (key.empty()) {
        auto& endpoint = state_->endpoint;
        if (endpoint && SUCCEEDED(endpoint->SetMasterVolumeLevelScalar(level, nullptr))) {
            changed = true;
            if (percent > 0) {
                endpoint->SetMute(FALSE, nullptr);
            }
        }
    } else if (const auto group = state_->groups.find(key); group != state_->groups.end()) {
        for (const auto& volume : group->second.volumes) {
            if (SUCCEEDED(volume->SetMasterVolume(level, nullptr))) {
                changed = true;
                if (percent > 0) {
                    volume->SetMute(FALSE, nullptr);
                }
            }
        }
    }
    const auto row = std::ranges::find(levels_, key, &AudioLevel::key);
    if (changed && row != levels_.end()) {
        row->percent = percent;
    }
    return changed;
}
