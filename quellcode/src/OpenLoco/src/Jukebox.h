#pragma once

#include "Types.hpp"
#include <filesystem>
#include <string>
#include <vector>

namespace OpenLoco::Environment
{
    enum class PathId : uint8_t;
}

namespace OpenLoco::Jukebox
{
    using MusicId = uint8_t;

    constexpr int32_t kNumMusicTracks = 30;
    static constexpr MusicId kNoSong = 0xFF;
    static constexpr uint16_t kBeginningOfTime = 0;
    static constexpr uint16_t kEndOfTime = 9999;

    struct MusicInfo
    {
        Environment::PathId pathId;
        StringId titleId;
        uint16_t startYear;
        uint16_t endYear;
        // >= 0: one of the player's own songs (see loadCustomMusic), played from a file in
        // the music folder instead of pathId.
        int16_t customIndex = -1;
    };

    // The player's own songs: WAV files in %AppData%\OpenLoco\music. They come after the 30
    // original tracks (ids kNumMusicTracks and up), play in every era and are always part of
    // the custom playlist. Called once at startup, after the language file is loaded.
    void loadCustomMusic();
    // %AppData%\OpenLoco\music - also where the in-game import puts converted songs.
    std::filesystem::path getCustomMusicFolder();
    uint8_t getNumTracks();
    bool isCustomTrack(MusicId track);
    const std::string& getCustomTrackPath(int16_t customIndex);

    enum class MusicSortMode : uint8_t
    {
        original, // In vanilla, music tracks were displayed in internal ID order.
        titleAscending,
        titleDescending,
        yearsAscending,
        yearsDescending,
    };

    const MusicInfo& getMusicInfo(MusicId track);
    bool isMusicPlaying();
    MusicId getCurrentTrack();
    StringId getSelectedTrackTitleId();
    std::vector<MusicId> makeAllMusicPlaylist(MusicSortMode ordering = MusicSortMode::original);
    std::vector<MusicId> makeSelectedPlaylist();

    const MusicInfo& changeTrack();
    bool requestTrack(MusicId track);
    bool skipCurrentTrack();
    bool disableMusic();
    bool enableMusic();
    void resetJukebox();
}
