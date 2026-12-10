#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace OpenLoco
{
    enum class CommandLineAction
    {
        none,
        host,
        join,
        uncompress,
        simulate,
        compare,
        help,
        version,
        intro,
    };

    struct CommandLineOptions
    {
        CommandLineAction action = CommandLineAction::none;
        std::string address;
        std::string path;
        std::string path2;
        std::optional<int32_t> ticks;
        std::string outputPath;
        std::string bind;
        std::optional<uint16_t> port{};
        std::string logLevels;
        std::string all;
        std::optional<std::string> locomotionDataPath{};
        // Multiplayer self test (Network/SelfTest.cpp). The value is the soak length in ticks
        // and only matters on the host; the client just has to be started with the option.
        std::optional<int32_t> selftest{};
        // Building object to put on show in the loaded save (Showcase.cpp).
        std::optional<std::string> showcase{};
        // Multiplayer edition (v4.10): --lightshot <frames>, follow a moving train and write
        // frames (Showcase.h).
        std::optional<int32_t> lightshot{};
        // v4.13 beta 4: --lampcalibrate measures the lamp positions of every vehicle model,
        // --lampcheck draws check sheets from data/vehicle-lights.yml (Graphics/VehicleLamps.h).
        bool lampCalibrate = false;
        bool lampCheck = false;
        bool lampTrack = false;
    };

    std::optional<CommandLineOptions> parseCommandLine(std::vector<std::string>&& argv);
    std::optional<int> runCommandLineOnlyCommand(const CommandLineOptions& options);
    const CommandLineOptions& getCommandLineOptions();
    void setCommandLineOptions(const CommandLineOptions& options);

    void printVersion();
    void printHelp();
}
