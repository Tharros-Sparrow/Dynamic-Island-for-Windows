#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

enum class MediaCommand { Previous, PlayPause, Next, Seek };

inline constexpr int mediaSeekSteps = 1000;

struct MediaTrack {
    std::wstring title;
    std::wstring artist;
    std::shared_ptr<const std::vector<std::uint8_t>> cover;
    std::uint64_t revision{};
    std::int64_t duration{}; // Milliseconds
    std::int64_t position{};
    bool playing{};
    bool canPrevious{};
    bool canPlayPause{};
    bool canNext{};
    bool canSeek{};

    bool operator==(const MediaTrack&) const = default;
};

class MediaPlayer {
public:
    MediaPlayer();
    ~MediaPlayer();

    std::shared_ptr<const MediaTrack> track() const;
    void control(MediaCommand action, std::uint64_t revision, int seek = 0);

private:
    struct State;
    std::unique_ptr<State> state_;
};
