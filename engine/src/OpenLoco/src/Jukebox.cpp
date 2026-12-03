#include "Jukebox.h"
#include <OpenLoco/Platform/Platform.h>
#include "Audio/Audio.h"
#include "Config.h"
#include "Date.h"
#include "Environment.h"
#include "Localisation/StringIds.h"
#include "Localisation/StringManager.h"
#include "Logging.h"
#include <algorithm>
#include <cctype>
#include <numeric>

using namespace OpenLoco::Environment;

namespace OpenLoco::Jukebox
{
    static MusicId currentTrack;  // 0x0050D434
    static MusicId previousTrack; // 0x0050D435
    static MusicId requestedNextTrack;

    // 0x004FE910
    static constexpr MusicInfo kMusicInfo[] = {
        { PathId::music_chuggin_along, StringIds::music_chuggin_along, 1925, 1933 },
        { PathId::music_long_dusty_road, StringIds::music_long_dusty_road, 1927, 1935 },
        { PathId::music_flying_high, StringIds::music_flying_high, 1932, 1940 },
        { PathId::music_gettin_on_the_gas, StringIds::music_gettin_on_the_gas, 1956, 1964 },
        { PathId::music_jumpin_the_rails, StringIds::music_jumpin_the_rails, 1953, 1961 },
        { PathId::music_smooth_running, StringIds::music_smooth_running, 1976, 1984 },
        { PathId::music_traffic_jam, StringIds::music_traffic_jam, 1973, 1981 },
        { PathId::music_never_stop_til_you_get_there, StringIds::music_never_stop_til_you_get_there, 1970, 1978 },
        { PathId::music_soaring_away, StringIds::music_soaring_away, 1990, kEndOfTime },
        { PathId::music_techno_torture, StringIds::music_techno_torture, 1993, kEndOfTime },
        { PathId::music_everlasting_high_rise, StringIds::music_everlasting_high_rise, 1996, kEndOfTime },
        { PathId::music_solace, StringIds::music_solace, 1912, 1920 },
        { PathId::music_chrysanthemum, StringIds::music_chrysanthemum, kBeginningOfTime, 1911 },
        { PathId::music_eugenia, StringIds::music_eugenia, kBeginningOfTime, 1908 },
        { PathId::music_the_ragtime_dance, StringIds::music_the_ragtime_dance, 1909, 1917 },
        { PathId::music_easy_winners, StringIds::music_easy_winners, kBeginningOfTime, 1914 },
        { PathId::music_setting_off, StringIds::music_setting_off, 1929, 1937 },
        { PathId::music_a_travellers_serenade, StringIds::music_a_travellers_serenade, 1940, 1948 },
        { PathId::music_latino_trip, StringIds::music_latino_trip, 1943, 1951 },
        { PathId::music_a_good_head_of_steam, StringIds::music_a_good_head_of_steam, 1950, 1958 },
        { PathId::music_hop_to_the_bop, StringIds::music_hop_to_the_bop, 1946, 1954 },
        { PathId::music_the_city_lights, StringIds::music_the_city_lights, 1980, 1988 },
        { PathId::music_steamin_down_town, StringIds::music_steamin_down_town, 1960, 1968 },
        { PathId::music_bright_expectations, StringIds::music_bright_expectations, 1983, 1991 },
        { PathId::music_mo_station, StringIds::music_mo_station, 1963, 1971 },
        { PathId::music_far_out, StringIds::music_far_out, 1966, 1974 },
        { PathId::music_running_on_time, StringIds::music_running_on_time, 1986, 1994 },
        { PathId::music_get_me_to_gladstone_bay, StringIds::music_get_me_to_gladstone_bay, 1918, 1926 },
        { PathId::music_sandy_track_blues, StringIds::music_sandy_track_blues, 1921, 1929 },
        { PathId::css5, StringIds::music_locomotion_title, kEndOfTime, kBeginningOfTime }
    };

    // --- The player's own songs ---------------------------------------------------------
    // Titles need a StringId to be shown like the original tracks. Ids from 8100 up are not
    // used by the language files; each custom title gets one, pointing at our own storage.
    static constexpr StringId kFirstCustomTitleId = 8100;
    static constexpr size_t kMaxCustomTracks = 64;
    static std::vector<MusicInfo> _customTracks;
    static std::vector<std::string> _customPaths;
    static std::vector<std::string> _customTitles;

    fs::path getCustomMusicFolder()
    {
        return Platform::getUserDirectory() / "music";
    }

    void loadCustomMusic()
    {
        _customTracks.clear();
        _customPaths.clear();
        _customTitles.clear();
        try
        {
            // %AppData%\OpenLoco\music. Not derived from PathId::save: that is the folder the
            // player last saved into (config lastSavePath) and can be anywhere - on one
            // machine it put the music folder at C:\Users\music (access denied).
            const auto folder = getCustomMusicFolder();
            Environment::autoCreateDirectory(folder);

            std::vector<fs::path> files;
            for (const auto& entry : fs::directory_iterator(folder))
            {
                auto extension = entry.path().extension().u8string();
                std::transform(extension.begin(), extension.end(), extension.begin(), ::tolower);
                if (entry.is_regular_file() && extension == ".wav")
                {
                    files.push_back(entry.path());
                }
            }
            std::sort(files.begin(), files.end());
            if (files.size() > kMaxCustomTracks)
            {
                Diagnostics::Logging::warn("MUSIC: {} songs found, only the first {} are used", files.size(), kMaxCustomTracks);
                files.resize(kMaxCustomTracks);
            }

            // Reserve first: the title pointers handed to the string table must not move.
            _customTitles.reserve(files.size());
            for (const auto& file : files)
            {
                const auto index = static_cast<int16_t>(_customTracks.size());
                _customPaths.push_back(file.u8string());
                _customTitles.push_back(file.stem().u8string());
                const StringId titleId = kFirstCustomTitleId + index;
                StringManager::swapString(titleId, _customTitles.back().c_str());
                _customTracks.push_back(MusicInfo{ PathId::css5, titleId, kBeginningOfTime, kEndOfTime, index });
            }
            Diagnostics::Logging::info("MUSIC: {} own song(s) in {}", _customTracks.size(), folder.u8string());
        }
        catch (const std::exception& e)
        {
            Diagnostics::Logging::error("MUSIC: could not read the music folder: {}", e.what());
        }
    }

    uint8_t getNumTracks()
    {
        return static_cast<uint8_t>(kNumMusicTracks + _customTracks.size());
    }

    bool isCustomTrack(MusicId track)
    {
        return track != kNoSong && track >= kNumMusicTracks;
    }

    const std::string& getCustomTrackPath(int16_t customIndex)
    {
        return _customPaths[customIndex];
    }

    const MusicInfo& getMusicInfo(MusicId track)
    {
        if (track >= kNumMusicTracks && static_cast<size_t>(track - kNumMusicTracks) < _customTracks.size())
        {
            const auto index = track - kNumMusicTracks;
            // Re-point the title every time: switching the language reloads the string
            // table, and our ids would then point nowhere.
            StringManager::swapString(_customTracks[index].titleId, _customTitles[index].c_str());
            return _customTracks[index];
        }
        return kMusicInfo[track];
    }

    bool isMusicPlaying()
    {
        return (currentTrack != kNoSong && Config::get().audio.playJukeboxMusic);
    }

    MusicId getCurrentTrack()
    {
        return currentTrack;
    }

    StringId getSelectedTrackTitleId()
    {
        if (requestedNextTrack != kNoSong)
        {
            return getMusicInfo(requestedNextTrack).titleId;
        }
        if (currentTrack != kNoSong)
        {
            return getMusicInfo(currentTrack).titleId;
        }
        return StringIds::music_none;
    }

    static void sortPlaylistByTitle(std::vector<uint8_t>& playlist, bool reversed = false)
    {
        // Sort alphabetically using lambda expression that compares localised music titles
        std::sort(playlist.begin(), playlist.end(), [reversed](int a, int b) {
            const char* aTitle = StringManager::getString(getMusicInfo(a).titleId);
            const char* bTitle = StringManager::getString(getMusicInfo(b).titleId);

            return !(strcoll(aTitle, bTitle) < 0) != !reversed;
        });
    }

    static void sortPlaylistByYear(std::vector<uint8_t>& playlist, bool reversed = false)
    {
        std::sort(playlist.begin(), playlist.end(), [reversed](int a, int b) {
            auto aStartYear = getMusicInfo(a).startYear;
            auto bStartYear = getMusicInfo(b).startYear;
            if (aStartYear != bStartYear)
            {
                return (aStartYear < bStartYear) != reversed;
            }
            auto aEndYear = getMusicInfo(a).endYear;
            auto bEndYear = getMusicInfo(b).endYear;
            return (aEndYear < bEndYear) != reversed;
        });
    }

    static void sortPlaylist(std::vector<uint8_t>& playlist, MusicSortMode mode)
    {
        switch (mode)
        {
            case MusicSortMode::original:
                // Assume it is already in this order.
                assert(std::is_sorted(playlist.cbegin(), playlist.cend()));
                break;

            case MusicSortMode::titleAscending:
                sortPlaylistByTitle(playlist);
                break;

            case MusicSortMode::titleDescending:
                sortPlaylistByTitle(playlist, true);
                break;

            case MusicSortMode::yearsAscending:
                sortPlaylistByYear(playlist);
                break;

            case MusicSortMode::yearsDescending:
                sortPlaylistByYear(playlist, true);
                break;

            default:
                throw Exception::RuntimeError("Unknown MusicSortMode");
        }
    }

    std::vector<MusicId> makeAllMusicPlaylist(MusicSortMode ordering)
    {
        std::vector<MusicId> playlist(getNumTracks());
        std::iota(playlist.begin(), playlist.end(), 0);
        sortPlaylist(playlist, ordering);
        return playlist;
    }

    static std::vector<MusicId> makeCurrentEraPlaylist()
    {
        auto playlist = std::vector<MusicId>();
        auto currentYear = getCurrentYear();

        for (auto i = 0; i < getNumTracks(); i++)
        {
            const auto& mi = getMusicInfo(i);
            if (currentYear >= mi.startYear && currentYear <= mi.endYear)
            {
                playlist.push_back(i);
            }
        }

        return playlist;
    }

    static std::vector<MusicId> makeCustomSelectionPlaylist()
    {
        auto playlist = std::vector<MusicId>();

        const auto& cfg = Config::get().audio;
        for (auto i = 0; i < kNumMusicTracks; i++)
        {
            if (cfg.customJukebox[i] & 1)
            {
                playlist.push_back(i);
            }
        }
        // The player's own songs have no entry in the saved selection; they are always in.
        for (auto i = kNumMusicTracks; i < getNumTracks(); i++)
        {
            playlist.push_back(static_cast<MusicId>(i));
        }

        return playlist;
    }

    std::vector<MusicId> makeSelectedPlaylist()
    {
        using Config::MusicPlaylistType;

        switch (Config::get().audio.playlist)
        {
            case MusicPlaylistType::currentEra:
                return makeCurrentEraPlaylist();

            case MusicPlaylistType::all:
                return makeAllMusicPlaylist();

            case MusicPlaylistType::custom:
                return makeCustomSelectionPlaylist();
        }

        throw Exception::RuntimeError("Invalid MusicPlaylistType");
    }

    static MusicId chooseNextMusicTrack(MusicId lastSong)
    {
        auto playlist = makeSelectedPlaylist();

        const auto& cfg = Config::get();
        if (playlist.empty() && cfg.audio.playlist != Config::MusicPlaylistType::currentEra)
        {
            playlist = makeCurrentEraPlaylist();
        }

        if (playlist.empty())
        {
            playlist = makeAllMusicPlaylist();
        }

        // Remove lastSong if it is present and not the only song, so that you do not get the same song twice.
        // Assumes there is no more than one occurence of that song in the playlist.
        if (playlist.size() > 1)
        {
            auto position = std::find(playlist.begin(), playlist.end(), lastSong);
            if (position != playlist.end())
            {
                playlist.erase(position);
            }
        }

        auto r = std::rand() % playlist.size();
        auto track = playlist[r];
        return track;
    }

    const MusicInfo& changeTrack()
    {
        previousTrack = currentTrack;
        if (requestedNextTrack != kNoSong)
        {
            currentTrack = requestedNextTrack;
            requestedNextTrack = kNoSong;
        }
        else
        {
            currentTrack = chooseNextMusicTrack(previousTrack);
        }

        // Return the information for this track so that Audio.cpp can get its PathId to play.
        return getMusicInfo(currentTrack);
    }

    // The player manually selects a song from the drop-down in the music options.
    bool requestTrack(MusicId track)
    {
        if (track == currentTrack)
        {
            return false;
        }

        requestedNextTrack = track;

        // Stop the currently playing song prematurely
        Audio::stopMusic();

        // Previously 0x0050D430 '_songProgress' would be set to 0 here, but that loco global was no longer used for anything.

        assert(requestedNextTrack != kNoSong); // "[None]" should not appear in the drop-down, how did you request it?

        return true;
    }

    // Prematurely stops the current song so that another can be played.
    bool skipCurrentTrack()
    {
        if (Config::get().audio.playJukeboxMusic == 0)
        {
            return false;
        }

        // By stopping the music, the next time OpenLoco::tick() calls Audio::playBackgroundMusic(),
        // it will detect that the channel is not playing anything, and so it will play the next music track.
        Audio::stopMusic();

        return true;
    }

    // When the player disables "Play Music" from the top toolbar, or clicks the stop button in the music options.
    bool disableMusic()
    {
        auto& cfg = Config::get().audio;

        if (cfg.playJukeboxMusic == 0)
        {
            return false;
        }

        cfg.playJukeboxMusic = 0;
        Config::write();

        Audio::stopMusic();
        currentTrack = kNoSong;

        return true;
    }

    bool enableMusic()
    {
        auto& cfg = Config::get().audio;

        if (cfg.playJukeboxMusic != 0)
        {
            return false;
        }

        cfg.playJukeboxMusic = 1;
        Config::write();

        return true;
    }

    void resetJukebox()
    {
        currentTrack = kNoSong;
        previousTrack = kNoSong;
        requestedNextTrack = kNoSong;
    }
}
