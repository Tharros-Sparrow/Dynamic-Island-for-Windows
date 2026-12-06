#pragma once

#include "media_player.h"

#include <atomic>
#include <optional>
#include <stop_token>
#include <string_view>

MediaService mediaService(std::wstring_view source);
MediaFavorite inspectMediaFavorite(const MediaTrack& track, std::optional<bool> save, std::stop_token stop);
bool sendSpotifyFavoriteShortcut(const MediaTrack& track, HWND initiator, std::atomic_bool& transferring, std::stop_token stop);
