#pragma once

#include "Input.h"
#include "Objects/Object.h"
#include <OpenLoco/Core/EnumFlags.hpp>
#include <OpenLoco/Engine/Input/ShortcutManager.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>

namespace OpenLoco::Config
{
    enum class MeasurementFormat : uint8_t
    {
        imperial = 0,
        metric = 1,
    };

    enum class NewsType : uint8_t
    {
        none = 0,
        ticker,
        newsWindow,
    };

    enum class ScreenMode
    {
        window,
        fullscreen,
        fullscreenBorderless
    };

    enum class MusicPlaylistType : uint8_t
    {
        currentEra,
        all,
        custom,
    };

    enum class WindowFrameStyle : uint8_t
    {
        background,
        solid,
        transparent,
    };

    struct Resolution
    {
        int32_t width{};
        int32_t height{};

        bool isPositive() const
        {
            return width > 0 && height > 0;
        }

        bool operator==(const Resolution& rhs) const
        {
            return width == rhs.width && height == rhs.height;
        }

        bool operator>(const Resolution& rhs) const
        {
            return width > rhs.width || height > rhs.height;
        }

        Resolution& operator*=(const float scalar)
        {
            width *= scalar;
            height *= scalar;
            return *this;
        }
    };

    struct Display
    {
        ScreenMode mode;
        uint32_t index{};
        Resolution windowResolution = { 800, 600 };
        Resolution fullscreenResolution;
        bool vsync = false;
    };

    using Playlist = std::array<bool, 30>;

    enum class PlaylistItem : uint8_t
    {
        chugginAlong,
        longDustyRoad,
        flyingHigh,
        gettinOnTheGas,
        jumpinTheRails,
        smoothRunning,
        trafficJam,
        neverStopTilYouGetThere,
        soaringAway,
        technoTorture,
        everlastingHighRise,
        solace,
        chrysanthemum,
        eugenia,
        theRagtimeDance,
        easyWinners,
        settingOff,
        aTravellersSerenade,
        latinoTrip,
        aGoodHeadOfSteam,
        hopToTheBop,
        theCityLights,
        steaminDownTown,
        brightExpectations,
        moStation,
        farOut,
        runningOnTime,
        getMeToGladstoneBay,
        sandyTrackBlues,
        locomotionTitle,
    };

    struct Audio
    {
        std::string device;
        int32_t mainVolume = -1100;
        int32_t masterVolume = 100;
        int32_t musicVolume = 100;
        int32_t effectsVolume = 100;
        int32_t vehiclesVolume = 100;
        int32_t uiVolume = 100;
        int32_t ambientVolume = 100;
        bool playJukeboxMusic = true;
        bool playTitleMusic = true;
        bool playNewsSounds = true;
        MusicPlaylistType playlist;
        Playlist customJukebox;
    };

    struct KeyboardShortcut
    {
        uint32_t keyCode;
        Input::KeyModifier modifiers;
    };

    struct Network
    {
        // On by default in this multiplayer edition: off, the title screen has no multiplayer
        // button, and every new player had to edit openloco.yml by hand before they could join.
        bool enabled{ true };
    };

    constexpr auto kMessageCriticalityCount = 6;

    // NB: int32_t is used for all numeric config variables for easier serialisation with yaml-cpp
    struct Config
    {
        Display display;
        Audio audio;
        Network network;
        std::string locoInstallPath;
        std::string lastSavePath;
        std::string lastLandscapePath;
        // Town name list for landscape generation: "" = names from the town names object,
        // "builtin:<id>" or the file name of an imported list in <user dir>	ownlists.
        std::string townNameList;
        // Scenario selection: rename the towns of a scenario with this list on start ("" keeps
        // the scenario's own names) and add all installed mod vehicles.
        std::string scenarioTownNameList;
        bool scenarioUseMods = false;

        std::string language = "en-GB";
        MeasurementFormat measurementFormat;
        ObjectHeader preferredCurrency;
        bool usePreferredCurrencyForNewGames = false;
        bool usePreferredCurrencyAlways = false;

        float scaleFactor = 1.0f;
        bool showFPS = false;
        // v5.0: draw the main view at twice the resolution of the interface (Graphics/HdSprites.h).
        // Only takes effect when HD packs are installed; switched in the view menu.
        bool hdWorld = false;
        bool uncapFPS = false;

        int32_t constructionMarker;
        bool gridlinesOnLandscape = false;
        int32_t heightMarkerOffset;
        bool landscapeSmoothing = true;
        bool showHeightAsUnits = false;
        int32_t stationNamesMinScale = 2;
        int32_t vehiclesMinScale = 2;

        bool allowMultipleInstances = false;
        bool cashPopupRendering = true;
        bool edgeScrolling = true;
        int32_t edgeScrollingSpeed = 12;
        WindowFrameStyle windowFrameStyle = WindowFrameStyle::background;
        bool zoomToCursor = true;

        NewsType newsSettings[kMessageCriticalityCount] = {
            NewsType::newsWindow,
            NewsType::newsWindow,
            NewsType::newsWindow,
            NewsType::newsWindow,
            NewsType::newsWindow,
            NewsType::newsWindow
        };

        int32_t autosaveAmount = 12;
        int32_t autosaveFrequency = 1;
        bool exportObjectsWithSaves = true;

        bool breakdownsDisabled = false;
        bool buildLockedVehicles = false;
        bool cheatsMenuEnabled = false;
        bool companyAIDisabled = false;
        // Per tick desync tracing (TICK-TRACE, TILE-RNG, PAY). Invaluable for hunting a
        // desync and far too heavy for normal play: it writes a line per tick to both the
        // console and the log file, which at fast forward is hundreds per second and stalls
        // the loop that also sends the network packets - long enough to trip the 15 second
        // connection timeout. Off unless someone is actually debugging.
        bool networkDesyncTrace = false;

        // Multiplayer comfort and safety (all only active in a networked game).
        // Both players share one company and one bank account: ask before a single command
        // costs at least this much, or before this game month's spending of this player
        // passes the monthly amount. 0 switches the respective check off.
        int32_t mpExpenseWarningSingle = 30000;
        int32_t mpExpenseWarningMonthly = 50000;
        // After a detected desync the client pulls a fresh world from the host by itself.
        bool mpAutoResync = true;
        // Host only: ask the router to forward the game port (UPnP). Pointless over a VPN.
        bool mpUpnp = false;
        // Day and night (Graphics/DayNight.cpp): purely visual, each player for themselves.
        bool dayNight = true;
        int32_t dayNightCycleDays = 30;
        // Zoomed out: no station names on top of each other, stops only under the mouse (World/StationLabels.h).
        bool stationNamesTidy = true;
        // Rain and snow now and then (Graphics/Weather.h): purely visual, each player for themselves.
        bool weather = true;
        // The light on hills runs softly from tile to tile (Gfx::Hd::smoothLandImage): purely visual.
        bool smoothLand = true;
        // Autosave by wall clock instead of by game month: on fast forward the monthly
        // autosave fired every few seconds on both machines.
        int32_t mpAutosaveMinutes = 5;
        // One-time migration of new default shortcuts into existing config files.
        int32_t mpShortcutDefaultsApplied = 0;
        bool disableVehicleLoadPenaltyCheat = false;
        bool displayLockedVehicles = false;
        bool invertRightMouseViewPan = false;
        // Multiplayer edition (v4.11): W A S D scroll the main view like the arrow keys.
        bool wasdScrolling = false;
        bool townGrowthDisabled = false;
        bool trainsReverseAtSignals = true;
        bool disableStationSizeLimit = false;
        bool showAiPlanningAsGhosts = false;
        bool keepCargoModifyPickup = false;

        bool usePreferredOwnerName = false;
        std::string preferredOwnerName;

        // Address of the last server joined from the title menu, offered again next time.
        std::string lastJoinAddress;
        bool usePreferredOwnerFace;
        ObjectHeader preferredOwnerFace;

        int32_t scenarioSelectedTab;

        std::map<Input::Shortcut, KeyboardShortcut> shortcuts;
    };

    Config& get();

    Config& read();
    void write();

    void resetShortcuts();
}
