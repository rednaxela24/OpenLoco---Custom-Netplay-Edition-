#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace OpenLoco::Audio::MusicImport
{
    struct LogLine
    {
        bool error{};
        std::string text;
    };

    struct Result
    {
        bool cancelled{};
        int imported{};
        int failed{};
        // Collected on the worker thread, written to the log by the main thread: the logger
        // is not meant to be used from two threads at once.
        std::vector<LogLine> log;
    };

    // Lets the player pick music files (MP3, WAV, M4A, WMA, FLAC - whatever Windows can
    // decode) and stores each as 16 bit PCM WAV in the given folder, which is the only format
    // the game's own loader plays.
    //
    // Dialog and conversion run on a worker thread so the game loop keeps going: in a network
    // game a blocked main thread froze both players for as long as the dialog was open.
    // Returns false when an import is already running (only one dialog at a time).
    bool startImport(const std::filesystem::path& musicFolder);

    bool isImportRunning();

    // Main thread, every frame: the result once the worker is done, otherwise nothing.
    std::optional<Result> takeFinishedImport();
}
