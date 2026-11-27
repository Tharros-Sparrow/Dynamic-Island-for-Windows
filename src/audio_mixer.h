#pragma once

#include "localization.h"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

struct AudioLevel {
    std::wstring key;
    std::wstring label;
    int percent{};

    bool operator==(const AudioLevel&) const = default;
};

class AudioMixer {
public:
    AudioMixer();
    ~AudioMixer();

    void refresh(Language language);
    bool setVolume(std::wstring_view key, int percent);
    const std::vector<AudioLevel>& levels() const { return levels_; }

private:
    struct State;
    std::unique_ptr<State> state_;
    std::vector<AudioLevel> levels_;
};
