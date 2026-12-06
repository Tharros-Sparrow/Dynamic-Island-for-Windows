#pragma once

#include <windows.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

enum class MediaCommand { Previous, PlayPause, Next, Seek, SetFavorite };
enum class MediaService { Other, Spotify, YandexMusic };
enum class MediaFavorite { Unknown, NotSaved, Saved, ToggleAvailable, Pending, Sent, Unavailable };

constexpr bool favoriteBusy(MediaFavorite favorite) {
    return favorite == MediaFavorite::Pending || favorite == MediaFavorite::Sent;
}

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
    MediaService service{};
    MediaFavorite favorite{};

    bool operator==(const MediaTrack&) const = default;
};

class MediaPlayer {
public:
    MediaPlayer();
    ~MediaPlayer();

    std::shared_ptr<const MediaTrack> track() const;
    void watchFavorites(bool watch);
    bool transferringFavoriteFocus() const;
    void control(MediaCommand action, std::uint64_t revision, int value = 0, HWND initiator = nullptr);

private:
    struct State;
    std::unique_ptr<State> state_;
};
