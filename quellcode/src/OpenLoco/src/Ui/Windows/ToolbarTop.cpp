#include "Audio/Audio.h"
#include "Config.h"
#include "Entities/EntityManager.h"
#include "Game.h"
#include "GameCommands/GameCommands.h"
#include "GameCommands/General/LoadSaveQuit.h"
#include "GameState.h"
#include "Graphics/Colour.h"
#include "Graphics/DrawingContext.h"
#include "Graphics/Gfx.h"
#include "Graphics/ImageIds.h"
#include "Graphics/RenderTarget.h"
#include "Input.h"
#include "Jukebox.h"
#include "Localisation/StringIds.h"
#include "MultiPlayer.h"
#include "Network/Network.h"
#include "Objects/InterfaceSkinObject.h"
#include "Objects/LandObject.h"
#include "Objects/ObjectManager.h"
#include "Objects/RoadObject.h"
#include "Objects/ObjectUtils.h"
#include "Objects/RoadStationObject.h"
#include "Objects/TrackObject.h"
#include "Objects/TrainStationObject.h"
#include "Construction/Construction.h"
#include "Objects/WaterObject.h"
#include "S5/S5.h"
#include "SceneManager.h"
#include "ToolbarTopCommon.h"
#include "Ui/Dropdown.h"
#include "Ui/PixelIcons.h"
#include "Ui/Screenshot.h"
#include "Ui/ToolManager.h"
#include "Ui/Widget.h"
#include "Ui/Widgets/ToolbarButtonWidget.h"
#include "Ui/WindowManager.h"
#include "Vehicles/Vehicle.h"
#include "Vehicles/VehicleHead.h"
#include "Vehicles/VehicleManager.h"
#include "World/CompanyManager.h"
#include "World/StationManager.h"
#include "World/TownManager.h"

#include <OpenLoco/Utility/LookupTable.hpp>

namespace OpenLoco::Ui::Windows::ToolbarTop::Game
{
    static uint8_t _lastPortOption; // 0x009C870D

    // Temporary storage for railroad menu dropdown (populated in mouseDown, consumed in dropdown callback)
    static AvailableTracksAndRoads _railroadMenuObjects;

    namespace Widx
    {
        enum
        {
            cheats_menu = Common::Widx::w2,
            // Own button for stations, bus and tram stops: they used to be reachable only
            // through the track/road menu and then the second tab of the construction window.
            road_station_menu = Common::Widx::towns_menu + 1,
            // v4.9: opens the route manager (RouteManager.cpp), left of the vehicles menu.
            route_manager_button,
        };
    }

    static constexpr auto _widgets = makeWidgets(
        Widgets::ToolbarButton({ 0, 0 }, { 30, 28 }, WindowColour::primary),
        Widgets::ToolbarButton({ 30, 0 }, { 30, 28 }, WindowColour::primary),
        Widgets::ToolbarButton({ 60, 0 }, { 30, 28 }, WindowColour::primary),

        Widgets::ToolbarButton({ 104, 0 }, { 30, 28 }, WindowColour::secondary),
        Widgets::ToolbarButton({ 134, 0 }, { 30, 28 }, WindowColour::secondary),
        Widgets::ToolbarButton({ 164, 0 }, { 30, 28 }, WindowColour::secondary),

        Widgets::ToolbarButton({ 267, 0 }, { 30, 28 }, WindowColour::tertiary),
        Widgets::ToolbarButton({ 387, 0 }, { 30, 28 }, WindowColour::tertiary),
        Widgets::ToolbarButton({ 357, 0 }, { 30, 28 }, WindowColour::tertiary),
        Widgets::ToolbarButton({ 417, 0 }, { 30, 28 }, WindowColour::tertiary),
        Widgets::ToolbarButton({ 417, 0 }, { 30, 28 }, WindowColour::tertiary),

        Widgets::ToolbarButton({ 490, 0 }, { 30, 28 }, WindowColour::quaternary),
        Widgets::ToolbarButton({ 520, 0 }, { 30, 28 }, WindowColour::quaternary),
        Widgets::ToolbarButton({ 460, 0 }, { 30, 28 }, WindowColour::quaternary),

        // road_station_menu (all stations) - positioned in prepareDraw, left of build vehicles
        Widgets::ToolbarButton({ 0, 0 }, { 30, 28 }, WindowColour::tertiary, Widget::kContentNull, StringIds::multiplayer_build_road_station),

        // route_manager_button - positioned in prepareDraw
        Widgets::ToolbarButton({ 0, 0 }, { 30, 28 }, WindowColour::quaternary, Widget::kContentNull, StringIds::tooltip_route_manager)

    );

    // Every track, road and tram type that currently has at least one station, bus stop or
    // tram stop to build - decides whether the station button is shown at all.
    static uint8_t _stationIconObject = 0xFF; // track/road whose station the button shows
    static uint8_t _lastStationKind = 2; // dropdown highlight: the kind picked last, bus stop at first

    static bool hasStations(uint8_t objIndex)
    {
        const bool isRoad = (objIndex & (1 << 7)) != 0;
        return !getAvailableCompatibleStations(objIndex, isRoad ? TransportMode::road : TransportMode::rail).empty();
    }

    static AvailableTracksAndRoads stationCapableTracksAndRoads()
    {
        AvailableTracksAndRoads result;
        const auto company = CompanyManager::getControllingId();
        const auto addIfStations = [&result](uint8_t objIndex) {
            if (std::find(result.begin(), result.end(), objIndex) == result.end() && hasStations(objIndex))
            {
                result.push_back(objIndex);
            }
        };
        for (auto objIndex : companyGetAvailableRailTracks(company))
        {
            addIfStations(objIndex);
        }
        for (auto objIndex : companyGetAvailableRoads(company))
        {
            addIfStations(objIndex);
        }
        return result;
    }

    static void drawStationKindIcon(Gfx::DrawingContext& drawingCtx, size_t kind, int32_t left, int32_t top);

    // One entry per kind of stop (StationPicker.cpp). The first version listed track and road
    // types here, which read as "I click stops and get roads". Same row height as the
    // build-vehicles menu; kinds not available yet are greyed out. The icons are hand drawn
    // (drawStationKindIcon): the vehicle sprites used before showed a train, a tram, a bus and
    // a lorry, which players read as "buy a vehicle", not "build a stop".
    static void stationMenuMouseDown(Window* window, WidgetIndex_t widgetIndex)
    {
        static constexpr StringId kKindNames[StationPicker::kNumKinds] = {
            StringIds::station_kind_rail,
            StringIds::station_kind_tram,
            StringIds::station_kind_bus,
            StringIds::station_kind_truck,
        };

        for (size_t i = 0; i < StationPicker::kNumKinds; i++)
        {
            Dropdown::add(i, StringIds::menu_station_kind_stringid, { kKindNames[i] });
        }
        Dropdown::showBelow(window, widgetIndex, StationPicker::kNumKinds, 25, (1 << 6));
        Dropdown::setItemPainter([](Gfx::DrawingContext& drawingCtx, size_t index, int32_t x, int32_t y) {
            drawStationKindIcon(drawingCtx, index, x + 1, y + 1);
        });
        for (size_t i = 0; i < StationPicker::kNumKinds; i++)
        {
            if (!StationPicker::isAvailable(i))
            {
                Dropdown::setItemDisabled(i);
            }
        }
        Dropdown::setHighlightedItem(_lastStationKind);
    }

    static void stationMenuDropdown(int16_t itemIndex)
    {
        if (itemIndex == -1)
        {
            itemIndex = Dropdown::getHighlightedItem();
        }
        if (itemIndex < 0 || itemIndex >= static_cast<int16_t>(StationPicker::kNumKinds) || !StationPicker::isAvailable(itemIndex))
        {
            return;
        }
        _lastStationKind = static_cast<uint8_t>(itemIndex);
        StationPicker::build(itemIndex);
    }

    enum class LoadSaveDropdownId
    {
        loadGame,
        saveGame,
        about,
        options,
        screenshot,
        giantScreenshot,
        server,
        quitToMenu,
        quitToDesktop
    };

    static const WindowEventList& getEvents();

    // 0x00438B26
    void open()
    {
        auto window = WindowManager::createWindow(
            WindowType::topToolbar,
            { 0, 0 },
            { Ui::width(), 28 },
            WindowFlags::stickToFront | WindowFlags::transparent | WindowFlags::noBackground,
            getEvents());
        window->setWidgets(_widgets);
        window->initScrollWidgets();

        Common::onOpen(*window);
        _lastPortOption = 0;

        auto skin = ObjectManager::get<InterfaceSkinObject>();
        if (skin != nullptr)
        {
            window->setColour(WindowColour::primary, skin->topToolbarPrimaryColour);
            window->setColour(WindowColour::secondary, skin->topToolbarSecondaryColour);
            window->setColour(WindowColour::tertiary, skin->topToolbarTertiaryColour);
            window->setColour(WindowColour::quaternary, skin->topToolbarQuaternaryColour);
        }
    }

    // 0x0043B0F7
    static void loadsaveMenuMouseDown(Window* window, WidgetIndex_t widgetIndex)
    {
        auto d = Dropdown::create()
                     .below(*window, widgetIndex)
                     .item(LoadSaveDropdownId::loadGame, StringIds::menu_load_game)
                     .item(LoadSaveDropdownId::saveGame, StringIds::menu_save_game)
                     .separator()
                     .item(LoadSaveDropdownId::about, StringIds::menu_about)
                     .item(LoadSaveDropdownId::options, StringIds::options)
                     .item(LoadSaveDropdownId::screenshot, StringIds::menu_screenshot)
                     .item(LoadSaveDropdownId::giantScreenshot, StringIds::menu_giant_screenshot);

        auto& newConfig = Config::get();
        if (newConfig.network.enabled)
        {
            d.separator();
            if (SceneManager::isNetworked())
            {
                if (SceneManager::isNetworkHost())
                {
                    d.item(LoadSaveDropdownId::server, StringIds::closeServer);
                }
                else
                {
                    d.item(LoadSaveDropdownId::server, StringIds::disconnect);
                }
            }
            else
            {
                d.item(LoadSaveDropdownId::server, StringIds::startServer);
            }
        }

        d.separator()
            .item(LoadSaveDropdownId::quitToMenu, StringIds::menu_quit_to_menu)
            .item(LoadSaveDropdownId::quitToDesktop, StringIds::menu_exit_openloco)
            .highlight(LoadSaveDropdownId::saveGame)
            .show();
    }

    // 0x0043B1C4
    static void prepareSaveGame()
    {
        ToolManager::toolCancel();

        // Networked games used to send the original Locomotion multiplayer save command (72)
        // here. OpenLoco never implemented it: "Save game" did nothing except, one frame
        // later, close every open window (flag 2 -> command 69). Saving is local - both
        // players hold the same world, each writes their own file.

        auto res = OpenLoco::Game::saveSaveGameOpen();
        if (!res)
        {
            // Cancelled by user
            Gfx::invalidateScreen();
            return;
        }

        auto path = fs::u8path(*res).replace_extension(S5::extensionSV5);
        OpenLoco::Game::setActiveSavePath(path.u8string());

        S5::SaveFlags flags = S5::SaveFlags::none;
        if (Config::get().exportObjectsWithSaves)
        {
            flags = S5::SaveFlags::packCustomObjects;
        }

        if (!S5::exportGameStateToFile(path, flags))
        {
            Error::open(StringIds::error_game_save_failed,
                        S5::lastSaveWasNotWritable() ? StringIds::save_failed_folder_not_writable : StringIds::null);
        }
    }

    static void startOrCloseServer()
    {
        if (SceneManager::isNetworked())
        {
            Network::close();
        }
        else
        {
            Network::openServer();
        }
    }

    // 0x0043B154
    static void loadsaveMenuDropdown([[maybe_unused]] Window* window, [[maybe_unused]] WidgetIndex_t widgetIndex, int16_t itemIndex)
    {
        auto id = Dropdown::getSelectedItem<LoadSaveDropdownId>(itemIndex);
        if (!id)
        {
            return;
        }

        switch (*id)
        {
            case LoadSaveDropdownId::loadGame:
                // Load game
                {
                    GameCommands::LoadSaveQuitGameArgs loadGameArgs{};
                    loadGameArgs.loadQuitMode = LoadOrQuitMode::loadGamePrompt;
                    loadGameArgs.saveMode = GameCommands::LoadSaveQuitGameArgs::SaveMode::promptSave;
                    GameCommands::doCommand(loadGameArgs, GameCommands::Flags::apply);
                }
                break;

            case LoadSaveDropdownId::saveGame:
                // Save game
                prepareSaveGame();
                break;

            case LoadSaveDropdownId::about:
                About::open();
                break;

            case LoadSaveDropdownId::options:
                Options::open();
                break;

            case LoadSaveDropdownId::screenshot:
                triggerScreenshotCountdown(10, ScreenshotType::regular);
                break;

            case LoadSaveDropdownId::giantScreenshot:
                triggerScreenshotCountdown(10, ScreenshotType::giant);
                break;

            case LoadSaveDropdownId::server:
                startOrCloseServer();
                break;

            case LoadSaveDropdownId::quitToMenu:
                // Return to title screen
                {
                    GameCommands::LoadSaveQuitGameArgs quitToMenuArgs{};
                    quitToMenuArgs.loadQuitMode = LoadOrQuitMode::returnToTitlePrompt;
                    quitToMenuArgs.saveMode = GameCommands::LoadSaveQuitGameArgs::SaveMode::promptSave;
                    GameCommands::doCommand(quitToMenuArgs, GameCommands::Flags::apply);
                }
                break;

            case LoadSaveDropdownId::quitToDesktop:
                // Exit to desktop
                {
                    GameCommands::LoadSaveQuitGameArgs quitToDesktopArgs{};
                    quitToDesktopArgs.loadQuitMode = LoadOrQuitMode::quitGamePrompt;
                    quitToDesktopArgs.saveMode = GameCommands::LoadSaveQuitGameArgs::SaveMode::promptSave;
                    GameCommands::doCommand(quitToDesktopArgs, GameCommands::Flags::apply);
                }
                break;
        }
    }

    // 0x0043B04B
    static void audioMenuMouseDown(Window* window, WidgetIndex_t widgetIndex)
    {
        Dropdown::add(0, StringIds::dropdown_without_checkmark, StringIds::menu_mute);
        Dropdown::add(1, StringIds::dropdown_without_checkmark, StringIds::menu_play_music);
        Dropdown::add(2, 0);
        Dropdown::add(3, StringIds::menu_open_audio_options);
        Dropdown::add(4, StringIds::menu_open_jukebox);
        Dropdown::showBelow(window, widgetIndex, 5, 0);

        if (!Audio::isAudioEnabled())
        {
            Dropdown::setItemSelected(0);
        }

        if (Config::get().audio.playJukeboxMusic)
        {
            Dropdown::setItemSelected(1);
        }

        Dropdown::setHighlightedItem(0);
    }

    // 0x0043B0B8
    static void audioMenuDropdown([[maybe_unused]] Window* window, [[maybe_unused]] WidgetIndex_t widgetIndex, int16_t itemIndex)
    {
        if (itemIndex == -1)
        {
            itemIndex = Dropdown::getHighlightedItem();
        }

        switch (itemIndex)
        {
            case 0: // "Mute"
                Audio::toggleSound();
                break;

            case 1: // "Play Music"
            {
                auto& config = Config::get().audio;
                if (config.playJukeboxMusic)
                {
                    Jukebox::disableMusic();
                }
                else
                {
                    Jukebox::enableMusic();
                }

                WindowManager::invalidate(WindowType::musicSelection);
                break;
            }

            case 3:
                Options::openAudioSettings();
                break;

            case 4:
                MusicJukebox::open();
                break;
        }
    }

    static void cheatsMenuMouseDown(Window* window, WidgetIndex_t widgetIndex)
    {
        Dropdown::add(0, StringIds::cheats);
        Dropdown::add(1, StringIds::tile_inspector);
        Dropdown::add(2, StringIds::open_scenario_options);
        Dropdown::add(3, StringIds::open_object_selection);
        Dropdown::add(4, 0);
        Dropdown::add(5, StringIds::dropdown_without_checkmark, StringIds::cheat_enable_sandbox_mode);
        Dropdown::add(6, StringIds::dropdown_without_checkmark, StringIds::cheat_allow_building_while_paused);
        Dropdown::add(7, StringIds::dropdown_without_checkmark, StringIds::cheat_allow_manual_driving);
        Dropdown::showBelow(window, widgetIndex, 8, 0);

        // Changing the loaded objects is local and would split the two worlds at once. Mods are
        // added before the server is opened (scenario option "use mods" or this window in
        // single player); a joining friend gets them with the world.
        if (SceneManager::isNetworked())
        {
            Dropdown::setItemDisabled(3);
        }

        if (SceneManager::isSandboxMode())
        {
            Dropdown::setItemSelected(5);
        }

        if (SceneManager::isPauseOverrideEnabled())
        {
            Dropdown::setItemSelected(6);
        }

        if (SceneManager::isDriverCheatEnabled())
        {
            Dropdown::setItemSelected(7);
        }
    }

    static void cheatsMenuDropdown([[maybe_unused]] Window* window, [[maybe_unused]] WidgetIndex_t widgetIndex, int16_t itemIndex)
    {
        if (itemIndex == -1)
        {
            itemIndex = 0;
        }

        switch (itemIndex)
        {
            case 0:
                Cheats::open();
                break;

            case 1:
                TileInspector::open();
                break;

            case 2:
                ScenarioOptions::open();
                break;

            case 3:
                if (!SceneManager::isNetworked())
                {
                    ObjectSelectionWindow::open();
                }
                break;

            case 5:
                if (!SceneManager::isSandboxMode())
                {
                    SceneManager::addSceneFlags(SceneManager::Flags::sandboxMode);
                }
                else
                {
                    SceneManager::removeSceneFlags(SceneManager::Flags::sandboxMode);
                }
                break;

            case 6:
                if (!SceneManager::isPauseOverrideEnabled())
                {
                    SceneManager::addSceneFlags(SceneManager::Flags::pauseOverrideEnabled);
                }
                else
                {
                    SceneManager::removeSceneFlags(SceneManager::Flags::pauseOverrideEnabled);
                }
                break;

            case 7:
                if (!SceneManager::isDriverCheatEnabled())
                {
                    SceneManager::addSceneFlags(SceneManager::Flags::driverCheatEnabled);
                }
                else
                {
                    SceneManager::removeSceneFlags(SceneManager::Flags::driverCheatEnabled);
                }
                break;
        }
    }

    // 0x0043A2B0
    static void railroadMenuMouseDown(Window* window, WidgetIndex_t widgetIndex)
    {
        // Load dropdown objects removing any that are not unlocked.
        // Note: This is not using player company id! This looks odd.
        _railroadMenuObjects = companyGetAvailableRailTracks(GameCommands::getUpdatingCompanyId());

        if (_railroadMenuObjects.size() == 0)
        {
            return;
        }

        auto companyColour = CompanyManager::getPlayerCompanyColour();

        // Add available objects to Dropdown.
        uint16_t highlightedItem = 0;

        for (auto i = 0u; i < _railroadMenuObjects.size(); i++)
        {
            uint32_t objImage;
            StringId objStringId;

            auto objIndex = _railroadMenuObjects[i];
            if ((objIndex & (1 << 7)) != 0)
            {
                auto road = ObjectManager::get<RoadObject>(objIndex & 0x7F);
                objStringId = road->name;
                objImage = Gfx::recolour(road->image, companyColour);
            }
            else
            {
                auto track = ObjectManager::get<TrackObject>(objIndex);
                objStringId = track->name;
                objImage = Gfx::recolour(track->image + TrackObj::ImageIds::kUiPreviewImage0, companyColour);
            }

            Dropdown::add(i, StringIds::menu_sprite_stringid_construction, { objImage, objStringId });

            if (objIndex == getGameState().lastRailroadOption)
            {
                highlightedItem = i;
            }
        }

        Dropdown::showBelow(window, widgetIndex, _railroadMenuObjects.size(), 25, (1 << 6));
        Dropdown::setHighlightedItem(highlightedItem);
    }

    // 0x0043A39F
    static void railroadMenuDropdown([[maybe_unused]] Window* window, [[maybe_unused]] WidgetIndex_t widgetIndex, int16_t itemIndex)
    {
        if (itemIndex == -1)
        {
            itemIndex = Dropdown::getHighlightedItem();
        }

        if (itemIndex == -1)
        {
            return;
        }

        uint8_t objIndex = _railroadMenuObjects[itemIndex];
        Construction::openWithFlags(objIndex);
    }

    // 0x0043A965
    static void portMenuMouseDown(Window* window, WidgetIndex_t widgetIndex)
    {
        uint8_t ddIndex = 0;
        auto interface = ObjectManager::get<InterfaceSkinObject>();
        if (getGameState().lastAirport != 0xFF)
        {
            Dropdown::add(ddIndex, StringIds::menu_sprite_stringid_construction, { interface->img + InterfaceSkin::ImageIds::toolbar_menu_airport, StringIds::menu_airport });
            Dropdown::setMenuOption(ddIndex, 0);
            ddIndex++;
        }

        if (getGameState().lastShipPort != 0xFF)
        {
            Dropdown::add(ddIndex, StringIds::menu_sprite_stringid_construction, { interface->img + InterfaceSkin::ImageIds::toolbar_menu_ship_port, StringIds::menu_ship_port });
            Dropdown::setMenuOption(ddIndex, 1);
            ddIndex++;
        }

        if (ddIndex == 0)
        {
            return;
        }

        Dropdown::showBelow(window, widgetIndex, ddIndex, 25, (1 << 6));

        ddIndex = 0;
        if (_lastPortOption != Dropdown::getMenuOption(0))
        {
            ddIndex++;
        }

        Dropdown::setHighlightedItem(ddIndex);
    }

    // 0x0043AA0A
    static void portMenuDropdown([[maybe_unused]] Window* window, [[maybe_unused]] WidgetIndex_t widgetIndex, int16_t itemIndex)
    {
        if (itemIndex == -1)
        {
            itemIndex = Dropdown::getHighlightedItem();
        }

        _lastPortOption = Dropdown::getMenuOption(itemIndex);

        if (_lastPortOption == 0)
        {
            Construction::openWithFlags(1U << 31);
        }
        else if (_lastPortOption == 1)
        {
            Construction::openWithFlags(1U << 30);
        }
    }

    struct VehicleTypeInterfaceParam
    {
        uint32_t image;
        uint32_t buildImage;
        StringId buildString;
        StringId numSingular;
        StringId numPlural;
    };

    // clang-format off
    static constexpr auto kVehicleTypeInterfaceParameters = Utility::buildLookupTable<VehicleType, VehicleTypeInterfaceParam>({
        { VehicleType::bus,      { InterfaceSkin::ImageIds::vehicle_buses_frame_0,      InterfaceSkin::ImageIds::build_vehicle_bus_frame_0,      StringIds::build_buses,    StringIds::num_buses_singular,     StringIds::num_buses_plural } },
        { VehicleType::aircraft, { InterfaceSkin::ImageIds::vehicle_aircraft_frame_0, InterfaceSkin::ImageIds::build_vehicle_aircraft_frame_0, StringIds::build_aircraft, StringIds::num_aircrafts_singular, StringIds::num_aircrafts_plural } },
        { VehicleType::ship,     { InterfaceSkin::ImageIds::vehicle_ships_frame_0,     InterfaceSkin::ImageIds::build_vehicle_ship_frame_0,     StringIds::build_ships,    StringIds::num_ships_singular,     StringIds::num_ships_plural } },
        { VehicleType::train,    { InterfaceSkin::ImageIds::vehicle_train_frame_0,    InterfaceSkin::ImageIds::build_vehicle_train_frame_0,    StringIds::build_trains,   StringIds::num_trains_singular,    StringIds::num_trains_plural } },
        { VehicleType::tram,     { InterfaceSkin::ImageIds::vehicle_trams_frame_0,     InterfaceSkin::ImageIds::build_vehicle_tram_frame_0,     StringIds::build_trams,    StringIds::num_trams_singular,     StringIds::num_trams_plural } },
        { VehicleType::truck,    { InterfaceSkin::ImageIds::vehicle_trucks_frame_0,    InterfaceSkin::ImageIds::build_vehicle_truck_frame_0,    StringIds::build_trucks,   StringIds::num_trucks_singular,    StringIds::num_trucks_plural } },
    });
    // clang-format on

    // 0x0043AD1F
    static void buildVehiclesMenuMouseDown(Window* window, WidgetIndex_t widgetIndex)
    {
        auto company = CompanyManager::get(CompanyManager::getControllingId());
        uint16_t availableVehicles = company->availableVehicles;

        auto companyColour = CompanyManager::getPlayerCompanyColour();
        auto interface = ObjectManager::get<InterfaceSkinObject>();

        uint8_t ddIndex = 0;
        for (uint8_t vehicleType = 0; vehicleType < vehicleTypeCount; vehicleType++)
        {
            if ((availableVehicles & (1 << vehicleType)) == 0)
            {
                continue;
            }

            auto& interface_param = kVehicleTypeInterfaceParameters.at(static_cast<VehicleType>(vehicleType));

            uint32_t vehicle_image = Gfx::recolour(interface_param.buildImage, companyColour);

            Dropdown::add(ddIndex, StringIds::menu_sprite_stringid, { interface->img + vehicle_image, interface_param.buildString });
            Dropdown::setMenuOption(ddIndex, vehicleType);

            ddIndex++;
        }

        Dropdown::showBelow(window, widgetIndex, ddIndex, 25, (1 << 6));
        Dropdown::setHighlightedItem(enumValue(getGameState().lastBuildVehiclesOption));
    }

    // 0x0043ADC7
    static void buildVehiclesMenuDropdown([[maybe_unused]] Window* window, [[maybe_unused]] WidgetIndex_t widgetIndex, int16_t itemIndex)
    {
        if (itemIndex == -1)
        {
            itemIndex = Dropdown::getHighlightedItem();
        }

        if (itemIndex == -1)
        {
            return;
        }

        itemIndex = Dropdown::getMenuOption(itemIndex);
        const auto vehicleType = static_cast<VehicleType>(itemIndex);
        getGameState().lastBuildVehiclesOption = vehicleType;

        BuildVehicle::openByType(vehicleType);
    }

    // 0x0043ABCB
    static void drawRouteManagerIcon(Gfx::DrawingContext& drawingCtx, int32_t left, int32_t top);
    static void drawRouteTypeIcon(Gfx::DrawingContext& drawingCtx, uint8_t vehicleType, int32_t left, int32_t top);

    // v4.12: the route manager opens from a dropdown like every other toolbar button (the
    // players' wish: everything else pops up, only this one needed a separate click). First
    // entry: all vehicles, with the route manager logo; then one entry per vehicle type with
    // the game's own vehicle sprite, each opening the window filtered to that type.
    static uint8_t _routeMenuFilters[1 + vehicleTypeCount]{};
    static uint8_t _routeMenuCount = 0;

    static void routeMenuMouseDown(Window* window, WidgetIndex_t widgetIndex)
    {
        const auto company = CompanyManager::getControllingId();
        const uint16_t availableVehicles = CompanyManager::get(company)->availableVehicles;

        uint16_t counts[vehicleTypeCount]{};
        uint16_t total = 0;
        for (auto* v : VehicleManager::VehicleList())
        {
            if (v->owner != company || v->has38Flags(Vehicles::Flags38::isGhost))
            {
                continue;
            }
            counts[static_cast<uint8_t>(v->vehicleType)]++;
            total++;
        }

        static constexpr StringId kTypeNames[vehicleTypeCount] = {
            StringIds::route_filter_trains,
            StringIds::route_filter_buses,
            StringIds::route_filter_trucks,
            StringIds::route_filter_trams,
            StringIds::route_filter_aircraft,
            StringIds::route_filter_ships,
        };

        uint8_t ddIndex = 0;
        Dropdown::add(ddIndex, StringIds::menu_icon_stringid, { StringIds::route_menu_all, total });
        _routeMenuFilters[ddIndex++] = 0;
        for (uint8_t vehicleType = 0; vehicleType < vehicleTypeCount; vehicleType++)
        {
            // Types the company can buy, and types it still owns from earlier years.
            if ((availableVehicles & (1 << vehicleType)) == 0 && counts[vehicleType] == 0)
            {
                continue;
            }
            // Drawn by the item painter (drawRouteTypeIcon), the text indented like the first entry.
            Dropdown::add(ddIndex, StringIds::menu_icon_stringid, { StringIds::route_menu_type, kTypeNames[vehicleType], counts[vehicleType] });
            _routeMenuFilters[ddIndex++] = static_cast<uint8_t>(vehicleType + 1);
        }
        _routeMenuCount = ddIndex;

        Dropdown::showBelow(window, widgetIndex, ddIndex, 25, (1 << 6));
        Dropdown::setItemPainter([](Gfx::DrawingContext& drawingCtx, size_t index, int32_t x, int32_t y) {
            if (index >= _routeMenuCount)
            {
                return;
            }
            const auto filter = _routeMenuFilters[index];
            if (filter == 0)
            {
                drawRouteManagerIcon(drawingCtx, x + 1, y + 1);
            }
            else
            {
                drawRouteTypeIcon(drawingCtx, static_cast<uint8_t>(filter - 1), x + 1, y + 1);
            }
        });
        Dropdown::setHighlightedItem(0);
    }

    static void routeMenuDropdown(int16_t itemIndex)
    {
        if (itemIndex == -1)
        {
            itemIndex = Dropdown::getHighlightedItem();
        }
        if (itemIndex < 0 || itemIndex >= _routeMenuCount)
        {
            return;
        }
        RouteManager::open(_routeMenuFilters[itemIndex]);
    }

    static void vehiclesMenuMouseDown(Window* window, WidgetIndex_t widgetIndex)
    {
        auto player_company_id = CompanyManager::getControllingId();
        auto company = CompanyManager::get(player_company_id);
        uint16_t availableVehicles = company->availableVehicles;

        auto companyColour = CompanyManager::getPlayerCompanyColour();
        auto interface = ObjectManager::get<InterfaceSkinObject>();

        uint16_t vehicle_counts[vehicleTypeCount]{ 0 };
        for (auto* v : VehicleManager::VehicleList())
        {
            if (v->owner != player_company_id)
            {
                continue;
            }

            if (v->has38Flags(Vehicles::Flags38::isGhost))
            {
                continue;
            }

            vehicle_counts[static_cast<uint8_t>(v->vehicleType)]++;
        }

        uint8_t ddIndex = 0;
        for (uint16_t vehicleType = 0; vehicleType < vehicleTypeCount; vehicleType++)
        {
            if ((availableVehicles & (1 << vehicleType)) == 0)
            {
                continue;
            }

            auto& interfaceParam = kVehicleTypeInterfaceParameters.at(static_cast<VehicleType>(vehicleType));

            uint32_t vehicleImage = Gfx::recolour(interfaceParam.image, companyColour);
            uint16_t vehicle_count = vehicle_counts[vehicleType];

            // TODO: replace with locale-based plurals.
            StringId vehicleStringId;
            if (vehicle_count == 1)
            {
                vehicleStringId = interfaceParam.numSingular;
            }
            else
            {
                vehicleStringId = interfaceParam.numPlural;
            }

            Dropdown::add(ddIndex, StringIds::menu_sprite_stringid, { interface->img + vehicleImage, vehicleStringId, vehicle_count });
            Dropdown::setMenuOption(ddIndex, vehicleType);

            ddIndex++;
        }

        Dropdown::showBelow(window, widgetIndex, ddIndex, 25, (1 << 6));
        Dropdown::setHighlightedItem(static_cast<uint8_t>(getGameState().lastVehicleType));
    }

    // 0x0043ACEF
    static void vehiclesMenuDropdown([[maybe_unused]] Window* window, [[maybe_unused]] WidgetIndex_t widgetIndex, int16_t itemIndex)
    {
        if (itemIndex == -1)
        {
            itemIndex = Dropdown::getHighlightedItem();
        }

        if (itemIndex == -1)
        {
            return;
        }

        auto vehicleType = VehicleType(Dropdown::getMenuOption(itemIndex));
        getGameState().lastVehicleType = vehicleType;

        VehicleList::open(CompanyManager::getControllingId(), vehicleType);
    }

    // 0x0043A4E9
    static void stationsMenuMouseDown(Window* window, WidgetIndex_t widgetIndex)
    {
        auto interface = ObjectManager::get<InterfaceSkinObject>();
        uint32_t sprite_base = interface->img;

        // Apply company colour.
        const auto companyColour = CompanyManager::getPlayerCompanyColour();
        sprite_base = Gfx::recolour(sprite_base, companyColour);

        Dropdown::add(0, StringIds::menu_sprite_stringid, { sprite_base + InterfaceSkin::ImageIds::all_stations, StringIds::all_stations });
        Dropdown::add(1, StringIds::menu_sprite_stringid, { sprite_base + InterfaceSkin::ImageIds::rail_stations, StringIds::rail_stations });
        Dropdown::add(2, StringIds::menu_sprite_stringid, { sprite_base + InterfaceSkin::ImageIds::road_stations, StringIds::road_stations });
        Dropdown::add(3, StringIds::menu_sprite_stringid, { sprite_base + InterfaceSkin::ImageIds::airports, StringIds::airports });
        Dropdown::add(4, StringIds::menu_sprite_stringid, { sprite_base + InterfaceSkin::ImageIds::ship_ports, StringIds::ship_ports });
        Dropdown::showBelow(window, widgetIndex, 5, 25, (1 << 6));
        Dropdown::setHighlightedItem(0);
    }

    // 0x0043A596
    static void stationsMenuDropdown([[maybe_unused]] Window* window, [[maybe_unused]] WidgetIndex_t widgetIndex, int16_t itemIndex)
    {
        if (itemIndex == -1)
        {
            itemIndex = Dropdown::getHighlightedItem();
        }

        if (itemIndex > 4)
        {
            return;
        }

        StationList::open(CompanyManager::getControllingId(), itemIndex);
    }

    // 0x0043A071
    static void onMouseDown(Window& window, WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id)
    {
        switch (widgetIndex)
        {
            case Common::Widx::loadsave_menu:
                loadsaveMenuMouseDown(&window, widgetIndex);
                break;

            case Common::Widx::audio_menu:
                audioMenuMouseDown(&window, widgetIndex);
                break;

            case Widx::cheats_menu:
                cheatsMenuMouseDown(&window, widgetIndex);
                break;

            case Common::Widx::railroad_menu:
                railroadMenuMouseDown(&window, widgetIndex);
                break;

            case Common::Widx::port_menu:
                portMenuMouseDown(&window, widgetIndex);
                break;

            case Common::Widx::build_vehicles_menu:
                buildVehiclesMenuMouseDown(&window, widgetIndex);
                break;

            case Common::Widx::vehicles_menu:
                vehiclesMenuMouseDown(&window, widgetIndex);
                break;

            case Common::Widx::stations_menu:
                stationsMenuMouseDown(&window, widgetIndex);
                break;

            case Widx::road_station_menu:
                stationMenuMouseDown(&window, widgetIndex);
                break;

            case Widx::route_manager_button:
                routeMenuMouseDown(&window, widgetIndex);
                break;

            default:
                Common::onMouseDown(&window, widgetIndex);
                break;
        }
    }

    static void onDropdown(Window& window, WidgetIndex_t widgetIndex, [[maybe_unused]] const WidgetId id, int16_t itemIndex)
    {
        switch (widgetIndex)
        {
            case Widx::road_station_menu:
                stationMenuDropdown(itemIndex);
                break;

            case Widx::route_manager_button:
                routeMenuDropdown(itemIndex);
                break;

            case Common::Widx::loadsave_menu:
                loadsaveMenuDropdown(&window, widgetIndex, itemIndex);
                break;

            case Common::Widx::audio_menu:
                audioMenuDropdown(&window, widgetIndex, itemIndex);
                break;

            case Widx::cheats_menu:
                cheatsMenuDropdown(&window, widgetIndex, itemIndex);
                break;

            case Common::Widx::railroad_menu:
                railroadMenuDropdown(&window, widgetIndex, itemIndex);
                break;

            case Common::Widx::port_menu:
                portMenuDropdown(&window, widgetIndex, itemIndex);
                break;

            case Common::Widx::build_vehicles_menu:
                buildVehiclesMenuDropdown(&window, widgetIndex, itemIndex);
                break;

            case Common::Widx::vehicles_menu:
                vehiclesMenuDropdown(&window, widgetIndex, itemIndex);
                break;

            case Common::Widx::stations_menu:
                stationsMenuDropdown(&window, widgetIndex, itemIndex);
                break;

                break;

            default:
                Common::onDropdown(&window, widgetIndex, itemIndex);
                break;
        }
    }

    // Pixel art for the station button, 26x23. Modelled on a German bus stop: yellow disc with
    // a green "H" on a pole, a green bus next to it, pavement below.
    // Route manager logo (v4.12, chosen by the players from three drafts; before: a clipboard):
    // a route network map - red, blue and green lines crossing at a large white interchange,
    // termini at the edges, on a dark ground. Same size and palette as the station button
    // icon; lines at least two pixels wide so they survive UI scaling.
    static constexpr const char* kRouteManagerIcon[] = {
        ".KKKKKKKKKKKKKKKKKKKKKKKK.",
        "KVVVVVVVVVKKKKVVVVVVVBBVVK",
        "KVVVVVVVVVKHHKVVVVVVBBVVVK",
        "KVVVVVVVVVKHHKVVVVVBBVVVVK",
        "KVVVVVVVVVKKKKVVVVBBVVVVVK",
        "KVVVVVVVVVVWWWVVVBBVVVVVVK",
        "KVVVVVVVVVVWWWVVBBVVVVVVVK",
        "KVVVVVVVVKKKKKKKBVVVVVVVVK",
        "KKKKKVVVVKHHHHHKVVVVVKKKKK",
        "KKHHKrrrrKHHHHHKrrrrrKHHKK",
        "KKHHKrrrrKHHHHHKrrrrrKHHKK",
        "KKKKKrrrrKHHHHHKrrrrrKKKKK",
        "KVVVVVVVVKHHHHHKVVVVVVVVVK",
        "KVVVVVVVVKKKKKKKVVVVVVVVVK",
        "KVVVVVVVBBVWWWVVVVVVVVVVVK",
        "KVVVVVVBBVVWWWVVVVVVVVVVVK",
        "KVVVVVBBVVVWWWVVVVVVVVVVVK",
        "KVVVVBBVVVVWWWVVVVVVVVVVVK",
        "KVVVBBVVVVKKKKVVVVVVVVVVVK",
        "KVVBBVVVVVKHHKVVVVVVVVVVVK",
        "KVBBVVVVVVKHHKVVVVVVVVVVVK",
        "KVVVVVVVVVKKKKVVVVVVVVVVVK",
        ".KKKKKKKKKKKKKKKKKKKKKKKK.",
    };

    // One pictogram per vehicle type for the route manager dropdown (v4.12), in VehicleType
    // order: train, bus, truck, tram, aircraft, ship. On purpose not the game's side-view
    // vehicle sprites, which the players see in every vehicle menu already ("always the same
    // pictures"): white transit-sign symbols - vehicles from the front, the aircraft from
    // above - on a badge in the line colours of the logo.
    static constexpr const char* kRouteTypeIcons[][23] = {
        {
            ".KKKKKKKKKKKKKKKKKKKKKKKK.",
            "KKrrrrrrrrrrrrrrrrrrrrrrKK",
            "KrrrrrrrrrrrrrrrrrrrrrrrrK",
            "KrrrrrrrrrrrrrrrrrrrrrrrrK",
            "KrrrrrrrHHHHHHHHHHrrrrrrrK",
            "KrrrrrHHHHHHHHHHHHHHrrrrrK",
            "KrrrrHHHHHHHHHHHHHHHHrrrrK",
            "KrrrrHHrrrrrrrrrrrrHHrrrrK",
            "KrrrrHHrrrrrrrrrrrrHHrrrrK",
            "KrrrrHHrrrrrrrrrrrrHHrrrrK",
            "KrrrrHHHHHHHHHHHHHHHHrrrrK",
            "KrrrrHHHHHHHHHHHHHHHHrrrrK",
            "KrrrrHHLLHHHHHHHHLLHHrrrrK",
            "KrrrrHHHHHHHHHHHHHHHHrrrrK",
            "KrrrrrHHHHHHHHHHHHHHrrrrrK",
            "KrrrrrrHHrrrrrrrrHHrrrrrrK",
            "KrrrrrHHrrrrrrrrrrHHrrrrrK",
            "KrrrHHHHHHHHHHHHHHHHHHrrrK",
            "KrrrrHrrHrrHrrHrrHrrHrrrrK",
            "KrrrrrrrrrrrrrrrrrrrrrrrrK",
            "KrrrrrrrrrrrrrrrrrrrrrrrrK",
            "KKrrrrrrrrrrrrrrrrrrrrrrKK",
            ".KKKKKKKKKKKKKKKKKKKKKKKK.",
        },
        {
            ".KKKKKKKKKKKKKKKKKKKKKKKK.",
            "KKOOOOOOOOOOOOOOOOOOOOOOKK",
            "KOOOOOOOOOOOOOOOOOOOOOOOOK",
            "KOOOOOOOOOOOOOOOOOOOOOOOOK",
            "KOOOOOOOOOOOOOOOOOOOOOOOOK",
            "KOOOOOHHHHHHHHHHHHHHOOOOOK",
            "KOOOOHHHHHHHHHHHHHHHHOOOOK",
            "KOOOOHHOOOOOOOOOOOOHHOOOOK",
            "KOOOHHHOOOOOOOOOOOOHHHOOOK",
            "KOOOHOHHOOOOOOOOOOHHOHOOOK",
            "KOOOOOHHOOOOOOOOOOHHOOOOOK",
            "KOOOOOHHHHHHHHHHHHHHOOOOOK",
            "KOOOOOHHHHHHHHHHHHHHOOOOOK",
            "KOOOOOHLLHHHHHHHHLLHOOOOOK",
            "KOOOOOHHHHHHHHHHHHHHOOOOOK",
            "KOOOOOHHOOHHHHHHOOHHOOOOOK",
            "KOOOOOHHHOOOOOOOOHHHOOOOOK",
            "KOOOOOHHHOOOOOOOOHHHOOOOOK",
            "KOOOOOOOOOOOOOOOOOOOOOOOOK",
            "KOOOOOOOOOOOOOOOOOOOOOOOOK",
            "KOOOOOOOOOOOOOOOOOOOOOOOOK",
            "KKOOOOOOOOOOOOOOOOOOOOOOKK",
            ".KKKKKKKKKKKKKKKKKKKKKKKK.",
        },
        {
            ".KKKKKKKKKKKKKKKKKKKKKKKK.",
            "KKBBBBBBBBBBBBBBBBBBBBBBKK",
            "KBBBBBBBBBBBBBBBBBBBBBBBBK",
            "KBBBBBBBBBBBBBBBBBBBBBBBBK",
            "KBBBBBBBBBBBBBBBBBBBBBBBBK",
            "KBBBBBBHHHHHHHHHHHHBBBBBBK",
            "KBBBBBHHHHHHHHHHHHHHBBBBBK",
            "KBBBBBHHBBBBBBBBBBHHBBBBBK",
            "KBBBHHHHBBBBBBBBBBHHHHBBBK",
            "KBBBHBHHBBBBBBBBBBHHBHBBBK",
            "KBBBBBHHHHHHHHHHHHHHBBBBBK",
            "KBBBBBHHBHBHBHBHBHHHBBBBBK",
            "KBBBBBHHBHBHBHBHBHHHBBBBBK",
            "KBBBBBHLLHHHHHHHHLLHBBBBBK",
            "KBBBBBHHHHHHHHHHHHHHBBBBBK",
            "KBBBBHHHHBBBBBBBBHHHHBBBBK",
            "KBBBBHHHHBBBBBBBBHHHHBBBBK",
            "KBBBBBBBBBBBBBBBBBBBBBBBBK",
            "KBBBBBBBBBBBBBBBBBBBBBBBBK",
            "KBBBBBBBBBBBBBBBBBBBBBBBBK",
            "KBBBBBBBBBBBBBBBBBBBBBBBBK",
            "KKBBBBBBBBBBBBBBBBBBBBBBKK",
            ".KKKKKKKKKKKKKKKKKKKKKKKK.",
        },
        {
            ".KKKKKKKKKKKKKKKKKKKKKKKK.",
            "KKRRRRRRRRRRRRRRRRRRRRRRKK",
            "KRRRRRRRRRRRRRRRRRRRRRRRRK",
            "KRRRRRRRRRRRRRRRRRRRRRRRRK",
            "KRRRRRRRRRRRRRRRRRRRRRRRRK",
            "KRRRRRRRHHHHHHHHHHRRRRRRRK",
            "KRRRRRRRRRRHHHHRRRRRRRRRRK",
            "KRRRRRRRRRRRHHRRRRRRRRRRRK",
            "KRRRRRRHHHHHHHHHHHHRRRRRRK",
            "KRRRRRHHHHHHHHHHHHHHRRRRRK",
            "KRRRRRHHRRRRRRRRRRHHRRRRRK",
            "KRRRRRHHRRRRRRRRRRHHRRRRRK",
            "KRRRRRHHRRRRRRRRRRHHRRRRRK",
            "KRRRRRHHHHHHHHHHHHHHRRRRRK",
            "KRRRRRHLLHHHHHHHHLLHRRRRRK",
            "KRRRRRHHHHHHHHHHHHHHRRRRRK",
            "KRRRRRRHHRRRRRRRRHHRRRRRRK",
            "KRRRHHHHHHHHHHHHHHHHHHRRRK",
            "KRRRRRRRRRRRRRRRRRRRRRRRRK",
            "KRRRRRRRRRRRRRRRRRRRRRRRRK",
            "KRRRRRRRRRRRRRRRRRRRRRRRRK",
            "KKRRRRRRRRRRRRRRRRRRRRRRKK",
            ".KKKKKKKKKKKKKKKKKKKKKKKK.",
        },
        {
            ".KKKKKKKKKKKKKKKKKKKKKKKK.",
            "KKWWWWWWWWWWWWWWWWWWWWWWKK",
            "KWWWWWWWWWWWWWWWWWWWWWWWWK",
            "KWWWWWWWWWWWWWWWWWWWWWWWWK",
            "KWWWWWWWWWWWHHWWWWWWWWWWWK",
            "KWWWWWWWWWWHHHHWWWWWWWWWWK",
            "KWWWWWWWWWWHHHHWWWWWWWWWWK",
            "KWWWWWWWWWWHHHHWWWWWWWWWWK",
            "KWWWWWWWWWHHHHHHWWWWWWWWWK",
            "KWWWWWWWHHHHHHHHHHWWWWWWWK",
            "KWWWWWHHHHHHHHHHHHHHWWWWWK",
            "KWWWHHHHHHHHHHHHHHHHHHWWWK",
            "KWWWHHHWWWWHHHHWWWWHHHWWWK",
            "KWWWWWWWWWWHHHHWWWWWWWWWWK",
            "KWWWWWWWWWWHHHHWWWWWWWWWWK",
            "KWWWWWWWWWWHHHHWWWWWWWWWWK",
            "KWWWWWWWWHHHHHHHHWWWWWWWWK",
            "KWWWWWWWHHHHHHHHHHWWWWWWWK",
            "KWWWWWWWWWWWWWWWWWWWWWWWWK",
            "KWWWWWWWWWWWWWWWWWWWWWWWWK",
            "KWWWWWWWWWWWWWWWWWWWWWWWWK",
            "KKWWWWWWWWWWWWWWWWWWWWWWKK",
            ".KKKKKKKKKKKKKKKKKKKKKKKK.",
        },
        {
            ".KKKKKKKKKKKKKKKKKKKKKKKK.",
            "KKUUUUUUUUUUUUUUUUUUUUUUKK",
            "KUUUUUUUUUUUUUUUUUUUUUUUUK",
            "KUUUUUUUUUUUUUUUUUUUUUUUUK",
            "KUUUUUUUUUUUUUUUUUUUUUUUUK",
            "KUUUUUUUUUUUUHHUUUUUUUUUUK",
            "KUUUUUUUUUUUUHHUUUUUUUUUUK",
            "KUUUUUUUUUUHHHHHHUUUUUUUUK",
            "KUUUUUUUUUUHUUHHHUUUUUUUUK",
            "KUUUUUUUHHHHHHHHHHHUUUUUUK",
            "KUUUUUUUHUHUHUHUHUHUUUUUUK",
            "KUUUHHHHHHHHHHHHHHHHHHUUUK",
            "KUUUUHHHHHHHHHHHHHHHHUUUUK",
            "KUUUUUHHHHHHHHHHHHHHUUUUUK",
            "KUUUUUUHHHHHHHHHHHHUUUUUUK",
            "KUUUUUUUUUUUUUUUUUUUUUUUUK",
            "KUUUHHUUHHUUHHUUHHUUHHUUUK",
            "KUUUUUHHUUHHUUHHUUHHUUUUUK",
            "KUUUUUUUUUUUUUUUUUUUUUUUUK",
            "KUUUUUUUUUUUUUUUUUUUUUUUUK",
            "KUUUUUUUUUUUUUUUUUUUUUUUUK",
            "KKUUUUUUUUUUUUUUUUUUUUUUKK",
            ".KKKKKKKKKKKKKKKKKKKKKKKK.",
        },
    };

    static void drawRouteManagerIcon(Gfx::DrawingContext& drawingCtx, int32_t left, int32_t top)
    {
        PixelIcons::draw(drawingCtx, kRouteManagerIcon, left, top);
    }

    static void drawRouteTypeIcon(Gfx::DrawingContext& drawingCtx, uint8_t vehicleType, int32_t left, int32_t top)
    {
        if (vehicleType < std::size(kRouteTypeIcons))
        {
            PixelIcons::draw(drawingCtx, kRouteTypeIcons[vehicleType], left, top);
        }
    }

    static constexpr const char* kStationButtonIcon[] = {
        "....KKKKK.................",
        "..KKgggggKK...............",
        ".KggYYYYYggK..............",
        ".KgGGYYYGGgK..............",
        "KgYGGYYYGGYgK.............",
        "KgYGGYYYGGYgK.............",
        "KgYGGGGGGGYgK.............",
        "KgYGGYYYGGYgK.............",
        "KgYGGYYYGGYgK.............",
        ".KgGGYYYGGgK..............",
        ".KggYYYYYggK..............",
        "..KKgggggKK...KKKKKKKKKKKK",
        "....KKKKK....KBBBBBBBBBBBK",
        "....KPPpK....KWWBWWBWWBWWK",
        "....KPPpK....KWWBWWBWWBWWK",
        "....KPPpK....KWWBWWBWWBWWK",
        "....KPPpK....KBBBBBBBBBBBK",
        "....KPPpK....KBBBBBBBBBBLK",
        "....KPPpK....KbbbbbbbbbbbK",
        "....KPPpK....KbbKKbbbbKKbK",
        "...KPPPppK....KKwwKKKKwwKK",
        "SSSSSSSSSSSSSSSSSSSSSSSSSS",
        "ssssssssssssssssssssssssss",
    };

    // One hand drawn icon per kind of stop for the dropdown, same size, palette and two pixel
    // strokes as the button icon above (thin lines blur at a non-integer UI scale). The bus stop
    // uses the button icon itself.
    static constexpr const char* kRailStationIcon[] = {
        "..........................",
        "..........KKKKKK..........",
        "........KKRRRRRRKK........",
        "......KKRRRRRRRRRRKK......",
        "....KKRRRRRRRRRRRRRRKK....",
        "..KKRRRRRRRRRRRRRRRRRRKK..",
        "KKKKKKKKKKKKKKKKKKKKKKKKKK",
        ".KEEEEEEEEEKKKKEEEEEEEEEK.",
        ".KEEEEEEEEKWWWWKEEEEEEEEK.",
        ".KEKKKKEEEKWKKWKEEEKKKKEK.",
        ".KEKWWKEEEKWWKWKEEEKWWKEK.",
        ".KEKWWKEEEEKKKKEEEEKWWKEK.",
        ".KEKKKKEEEEKKKKEEEEKKKKEK.",
        ".KEEEEEEEEEKDDKEEEEEEEEEK.",
        ".KEEEEEEEEEKDDKEEEEEEEEEK.",
        "KKKKKKKKKKKKKKKKKKKKKKKKKK",
        "PPPPPPPPPPPPPPPPPPPPPPPPPP",
        "pppppppppppppppppppppppppp",
        "..........................",
        "MMMMMMMMMMMMMMMMMMMMMMMMMM",
        "mmmmmmmmmmmmmmmmmmmmmmmmmm",
        "tt..tt..tt..tt..tt..tt..tt",
        "tt..tt..tt..tt..tt..tt..tt",
    };

    static constexpr const char* kTramStopIcon[] = {
        "..........................",
        "........VVVVVVVVVVVVVVVVVV",
        "........VVVVVVVVVVVVVVVVVV",
        ".KKKKKK.........KK........",
        "KGGYYGGK.......K..K.......",
        "KGGYYGGK......K....K......",
        "KGGGGGGK.......K..K.......",
        "KGGYYGGK........KK........",
        "KGGYYGGKKKKKKKKKKKKKKKKKKK",
        ".KKKKKK.KRRRRRRRRRRRRRRRRK",
        "..KPPK..KRWWWRWWWRWWWRWWRK",
        "..KPPK..KRWWWRWWWRWWWRWWRK",
        "..KPPK..KRWWWRWWWRWWWRWWRK",
        "..KPPK..KRRRRRRRRRRRRRRRRK",
        "..KPPK..KYYYYYYYYYYYYYYYYK",
        "..KPPK..KRRRRRRRRRRRRRRRRK",
        "..KPPK..KRRRRRRRRRRRRRRRRK",
        "..KPPK..KKKKKKKKKKKKKKKKKK",
        "..KPPK....KK.KK....KK.KK..",
        "MMMMMMMMMMMMMMMMMMMMMMMMMM",
        "mmmmmmmmmmmmmmmmmmmmmmmmmm",
        "SSSSSSSSSSSSSSSSSSSSSSSSSS",
        "ssssssssssssssssssssssssss",
    };

    static constexpr const char* kTruckStopIcon[] = {
        "..........................",
        "..........................",
        "..........................",
        "..........................",
        ".......KKKKKKKKKKKKK......",
        ".......KOOOOOOOOOOOK......",
        ".......KOOooOOooOOOK......",
        ".......KOOooOOooOOOK......",
        "..KKKKKKOOooOOooOOOK.KKKKK",
        ".KWWWUKKOOooOOooOOOK.KCCCK",
        "KWWWWUKKOOooOOooOOOK.KCcCK",
        "KWWWWUKKOOooOOooOOOK.KCCCK",
        "KUUUUUKKOOooOOooOOOK.KKKKK",
        "KUUUUUKKOOooOOooOOOK.KCCCK",
        "KUULUUKKOOOOOOOOOOOK.KCcCK",
        "KUUUUUKKOOOOOOOOOOOK.KCCCK",
        "KKKKKKKKKKKKKKKKKKKK.KKKKK",
        "KKKKKKKKKKKKKKKKKKKK.ppppp",
        "..KKK.........KKK.KKK.....",
        "..KwK.........KwK.KwK.....",
        "..KKK.........KKK.KKK.....",
        "SSSSSSSSSSSSSSSSSSSSSSSSSS",
        "ssssssssssssssssssssssssss",
    };

    // Order as StationPicker's kinds: rail, tram, bus, truck.
    static void drawStationKindIcon(Gfx::DrawingContext& drawingCtx, size_t kind, int32_t left, int32_t top)
    {
        switch (kind)
        {
            case 0: PixelIcons::draw(drawingCtx, kRailStationIcon, left, top); break;
            case 1: PixelIcons::draw(drawingCtx, kTramStopIcon, left, top); break;
            case 2: PixelIcons::draw(drawingCtx, kStationButtonIcon, left, top); break;
            case 3: PixelIcons::draw(drawingCtx, kTruckStopIcon, left, top); break;
            default: break;
        }
    }

    static void drawStationButtonIcon(Gfx::DrawingContext& drawingCtx, int32_t left, int32_t top)
    {
        PixelIcons::draw(drawingCtx, kStationButtonIcon, left, top);
    }

    // 0x00439DE4
    static void draw(Window& window, Gfx::DrawingContext& drawingCtx)
    {
        Common::draw(window, drawingCtx);

        const auto companyColour = CompanyManager::getPlayerCompanyColour();

        if (!window.widgets[Widx::route_manager_button].hidden)
        {
            const auto& widget = window.widgets[Widx::route_manager_button];
            // Pressed in while its dropdown is open, like the game's own buttons.
            const int32_t pressed = Input::isDropdownActive(Ui::WindowType::topToolbar, window.number, Widx::route_manager_button) ? 1 : 0;
            drawRouteManagerIcon(drawingCtx, window.x + widget.left + 1, window.y + widget.top + 2 + pressed);
        }

        if (!window.widgets[Widx::road_station_menu].hidden)
        {
            // A hand drawn stop sign ("H" on a pole) with a bus. Players did not recognise the
            // half size station sprite used before as "build a stop" - see StationPicker.cpp.
            const auto& widget = window.widgets[Widx::road_station_menu];
            drawStationButtonIcon(drawingCtx, window.x + widget.left + 1, window.y + widget.top + 2);
        }

        if (!window.widgets[Common::Widx::railroad_menu].hidden)
        {
            uint32_t x = window.widgets[Common::Widx::railroad_menu].left + window.x;
            uint32_t y = window.widgets[Common::Widx::railroad_menu].top + window.y;
            uint32_t fg_image = 0;

            // Figure out what icon to show on the button face.
            uint8_t ebx = getGameState().lastRailroadOption;
            if ((ebx & (1 << 7)) != 0)
            {
                ebx = ebx & ~(1 << 7);
                auto obj = ObjectManager::get<RoadObject>(ebx);
                fg_image = Gfx::recolour(obj->image, companyColour);
            }
            else
            {
                auto obj = ObjectManager::get<TrackObject>(ebx);
                fg_image = Gfx::recolour(obj->image + TrackObj::ImageIds::kUiPreviewImage0, companyColour);
            }

            auto interface = ObjectManager::get<InterfaceSkinObject>();
            uint32_t bg_image = Gfx::recolour(interface->img + InterfaceSkin::ImageIds::toolbar_empty_transparent, window.getColour(WindowColour::tertiary).c());

            y--;
            if (Input::isDropdownActive(Ui::WindowType::topToolbar, window.number, Common::Widx::railroad_menu))
            {
                y++;
                bg_image++;
            }

            drawingCtx.drawImage(x, y, fg_image);

            y = window.widgets[Common::Widx::railroad_menu].top + window.y;
            drawingCtx.drawImage(x, y, bg_image);
        }

        {
            uint32_t x = window.widgets[Common::Widx::vehicles_menu].left + window.x;
            uint32_t y = window.widgets[Common::Widx::vehicles_menu].top + window.y;

            static constexpr uint32_t button_face_image_ids[] = {
                InterfaceSkin::ImageIds::vehicle_train_frame_0,
                InterfaceSkin::ImageIds::vehicle_buses_frame_0,
                InterfaceSkin::ImageIds::vehicle_trucks_frame_0,
                InterfaceSkin::ImageIds::vehicle_trams_frame_0,
                InterfaceSkin::ImageIds::vehicle_aircraft_frame_0,
                InterfaceSkin::ImageIds::vehicle_ships_frame_0,
            };

            auto interface = ObjectManager::get<InterfaceSkinObject>();
            uint32_t fg_image = Gfx::recolour(interface->img + button_face_image_ids[static_cast<uint8_t>(getGameState().lastVehicleType)], companyColour);
            uint32_t bg_image = Gfx::recolour(interface->img + InterfaceSkin::ImageIds::toolbar_empty_transparent, window.getColour(WindowColour::quaternary).c());

            y--;
            if (Input::isDropdownActive(Ui::WindowType::topToolbar, window.number, Common::Widx::vehicles_menu))
            {
                y++;
                bg_image++;
            }

            drawingCtx.drawImage(x, y, fg_image);

            y = window.widgets[Common::Widx::vehicles_menu].top + window.y;
            drawingCtx.drawImage(x, y, bg_image);
        }

        {
            uint32_t x = window.widgets[Common::Widx::build_vehicles_menu].left + window.x;
            uint32_t y = window.widgets[Common::Widx::build_vehicles_menu].top + window.y;

            static constexpr uint32_t kBuildVehicleImages[] = {
                InterfaceSkin::ImageIds::toolbar_build_vehicle_train,
                InterfaceSkin::ImageIds::toolbar_build_vehicle_bus,
                InterfaceSkin::ImageIds::toolbar_build_vehicle_truck,
                InterfaceSkin::ImageIds::toolbar_build_vehicle_tram,
                InterfaceSkin::ImageIds::toolbar_build_vehicle_airplane,
                InterfaceSkin::ImageIds::toolbar_build_vehicle_boat,
            };

            // Figure out what icon to show on the button face.
            auto interface = ObjectManager::get<InterfaceSkinObject>();
            uint32_t fg_image = Gfx::recolour(interface->img + kBuildVehicleImages[enumValue(getGameState().lastBuildVehiclesOption)], companyColour);

            if (Input::isDropdownActive(Ui::WindowType::topToolbar, window.number, Common::Widx::build_vehicles_menu))
            {
                fg_image++;
            }

            drawingCtx.drawImage(x, y, fg_image);
        }
    }

    // 0x00439BCB
    static void prepareDraw(Window& window)
    {
        auto interface = ObjectManager::get<InterfaceSkinObject>();

        if (!Audio::isAudioEnabled())
        {
            window.activatedWidgets |= (1 << Common::Widx::audio_menu);
            window.widgets[Common::Widx::audio_menu].image = Gfx::recolour(interface->img + InterfaceSkin::ImageIds::toolbar_audio_inactive, window.getColour(WindowColour::primary).c());
        }
        else
        {
            window.activatedWidgets &= ~(1 << Common::Widx::audio_menu);
            window.widgets[Common::Widx::audio_menu].image = Gfx::recolour(interface->img + InterfaceSkin::ImageIds::toolbar_audio_active, window.getColour(WindowColour::primary).c());
        }

        const bool cheatsOn = Config::get().cheatsMenuEnabled;
        window.widgets[Widx::cheats_menu].hidden = !cheatsOn;

        const auto& refWidget = window.widgets[cheatsOn ? enumValue(Widx::cheats_menu) : enumValue(Common::Widx::audio_menu)];
        const auto offsetWidget = [&window, refWidget](uint8_t widgetIndex, uint8_t index) {
            auto& widget = window.widgets[widgetIndex];
            widget.left = refWidget.left + 14 + (refWidget.width() * index);
            widget.right = widget.left + refWidget.width() - 1;
        };

        offsetWidget(Common::Widx::zoom_menu, 1);
        offsetWidget(Common::Widx::rotate_menu, 2);
        offsetWidget(Common::Widx::view_menu, 3);

        if (_lastPortOption == 0
            && getGameState().lastAirport == 0xFF
            && getGameState().lastShipPort != 0xFF)
        {
            _lastPortOption = 1;
        }

        window.widgets[Common::Widx::loadsave_menu].image = Gfx::recolour(interface->img + InterfaceSkin::ImageIds::toolbar_loadsave);
        window.widgets[Widx::cheats_menu].image = Gfx::recolour(interface->img + InterfaceSkin::ImageIds::toolbar_cogwheels);
        window.widgets[Common::Widx::zoom_menu].image = Gfx::recolour(interface->img + InterfaceSkin::ImageIds::toolbar_zoom);
        window.widgets[Common::Widx::rotate_menu].image = Gfx::recolour(interface->img + InterfaceSkin::ImageIds::toolbar_rotate);
        window.widgets[Common::Widx::view_menu].image = Gfx::recolour(interface->img + InterfaceSkin::ImageIds::toolbar_view);

        window.widgets[Common::Widx::terraform_menu].image = Gfx::recolour(interface->img + InterfaceSkin::ImageIds::toolbar_terraform);
        window.widgets[Common::Widx::railroad_menu].image = Gfx::recolour(interface->img + InterfaceSkin::ImageIds::toolbar_empty_opaque);
        window.widgets[Common::Widx::road_menu].image = Gfx::recolour(interface->img + InterfaceSkin::ImageIds::toolbar_empty_opaque);
        window.widgets[Common::Widx::port_menu].image = Gfx::recolour(interface->img + InterfaceSkin::ImageIds::toolbar_empty_opaque);
        window.widgets[Common::Widx::build_vehicles_menu].image = Gfx::recolour(interface->img + InterfaceSkin::ImageIds::toolbar_empty_opaque);

        window.widgets[Common::Widx::vehicles_menu].image = Gfx::recolour(interface->img + InterfaceSkin::ImageIds::toolbar_empty_opaque);
        window.widgets[Common::Widx::stations_menu].image = Gfx::recolour(interface->img + InterfaceSkin::ImageIds::toolbar_stations);

        Common::prepareTownWidget(window);

        if (_lastPortOption == 0)
        {
            window.widgets[Common::Widx::port_menu].image = Gfx::recolour(interface->img + InterfaceSkin::ImageIds::toolbar_airports);
        }
        else
        {
            window.widgets[Common::Widx::port_menu].image = Gfx::recolour(interface->img + InterfaceSkin::ImageIds::toolbar_ports);
        }

        window.widgets[Common::Widx::road_menu].hidden = !(getGameState().lastRoadOption != 0xFF);
        window.widgets[Common::Widx::railroad_menu].hidden = !(getGameState().lastRailroadOption != 0xFF);
        window.widgets[Common::Widx::port_menu].hidden = !(getGameState().lastAirport != 0xFF || getGameState().lastShipPort != 0xFF);

        uint32_t x = std::max(640, Ui::width()) - 1;
        window.widgets[Widx::route_manager_button].image = Gfx::recolour(interface->img + InterfaceSkin::ImageIds::toolbar_empty_opaque);
        Common::rightAlignTabs(&window, x, { Common::Widx::towns_menu, Common::Widx::stations_menu, Common::Widx::vehicles_menu, Widx::route_manager_button });
        x -= 11;
        Common::rightAlignTabs(&window, x, { Common::Widx::build_vehicles_menu });

        if (!window.widgets[Common::Widx::port_menu].hidden)
        {
            Common::rightAlignTabs(&window, x, { Common::Widx::port_menu });
        }

        // Station button: shown as soon as any track, road or tram type has a station to build.
        // Its face shows a bus stop when there is one, otherwise a train station.
        {
            const auto capable = stationCapableTracksAndRoads();
            _stationIconObject = 0xFF;
            for (auto objIndex : capable)
            {
                if ((objIndex & (1 << 7)) != 0)
                {
                    _stationIconObject = objIndex;
                    break;
                }
            }
            if (_stationIconObject == 0xFF && !capable.empty())
            {
                _stationIconObject = capable[0];
            }
        }
        window.widgets[Widx::road_station_menu].hidden = _stationIconObject == 0xFF;
        window.widgets[Widx::road_station_menu].image = Gfx::recolour(interface->img + InterfaceSkin::ImageIds::toolbar_empty_opaque);

        // Between the vehicle/port buttons and the construction buttons it belongs to.
        if (!window.widgets[Widx::road_station_menu].hidden)
        {
            Common::rightAlignTabs(&window, x, { Widx::road_station_menu });
        }

        if (!window.widgets[Common::Widx::road_menu].hidden)
        {
            Common::rightAlignTabs(&window, x, { Common::Widx::road_menu });
        }

        if (!window.widgets[Common::Widx::railroad_menu].hidden)
        {
            Common::rightAlignTabs(&window, x, { Common::Widx::railroad_menu });
        }

        Common::rightAlignTabs(&window, x, { Common::Widx::terraform_menu });
    }

    // Sliding along the toolbar with a menu open opens the neighbouring menu - now also the
    // station menu, which is a normal dropdown since v3.7.
    static void onMouseHover(Window& window, WidgetIndex_t widgetIndex, const WidgetId id)
    {
        // The route manager is a dropdown since v4.12, so it opens on sliding over it as well.
        onMouseDown(window, widgetIndex, id);
    }

    static constexpr WindowEventList kEvents = {
        .onResize = Common::onResize,
        .onMouseHover = onMouseHover,
        .onMouseDown = onMouseDown,
        .onDropdown = onDropdown,
        .onUpdate = Common::onUpdate,
        .prepareDraw = prepareDraw,
        .draw = draw,
    };

    static const WindowEventList& getEvents()
    {
        return kEvents;
    }
}
