#include "Film.h"
#include "Entities/EntityManager.h"
#include "Environment.h"
#include "GameCommands/GameCommands.h"
#include "GameCommands/Track/CreateTrack.h"
#include "GameCommands/Vehicles/CreateVehicle.h"
#include "GameCommands/Vehicles/VehicleChangeRunningMode.h"
#include "GameCommands/Vehicles/VehiclePlace.h"
#include "Logging.h"
#include "Map/BuildingElement.h"
#include "Map/Track/TrackData.h"
#include "Map/TileManager.h"
#include "Network.h"
#include "Objects/ObjectManager.h"
#include "Objects/VehicleObject.h"
#include "Scenario/ScenarioManager.h"
#include "SceneManager.h"
#include "Ui/Screenshot.h"
#include "Ui/ViewportInteraction.h"
#include "Ui/Window.h"
#include "Ui/WindowManager.h"
#include "Vehicles/Vehicle.h"
#include "Vehicles/VehicleBody.h"
#include "Vehicles/VehicleBogie.h"
#include "Vehicles/VehicleHead.h"
#include "Vehicles/VehicleManager.h"
#include "World/Company.h"
#include "World/CompanyManager.h"
#include "World/Town.h"
#include "World/TownManager.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fmt/format.h>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

using namespace OpenLoco::Diagnostics;
using namespace OpenLoco::World;

namespace OpenLoco::Ui::Windows::Construction
{
    Window* openWithFlags(uint32_t flags);
}

namespace OpenLoco::Network::Film
{
    static constexpr int kPieces = 22;
    static constexpr uint32_t kPieceTicks = 20;
    static constexpr uint32_t kFirstPiece = 150;
    static constexpr uint32_t kTrain = kFirstPiece + kPieces / 2 * kPieceTicks + 60;
    static constexpr uint32_t kEnd = kTrain + 460;
    static constexpr uint32_t kFrameTicks = 2;

    // What the host found and told the client.
    struct Plan
    {
        uint32_t start;
        Pos3 first;
        uint8_t rotation;
        uint8_t trackObject;
    };

    static std::optional<Plan> _plan;
    static uint32_t _readyAt = 0;
    static bool _asked = false;
    static int _nextPiece = 0;
    static int _nextStep = 0;
    static uint32_t _nextFrame = 0;
    static uint32_t _written = 0;
    static EntityId _newTrain = EntityId::null;
    static std::vector<uint16_t> _stock;
    static size_t _bought = 0;
    static std::vector<EntityId> _before; // the trains there were before the host bought one

    static const char* folder()
    {
        static const char* value = std::getenv("OPENLOCO_FILM");
        return value;
    }

    template<typename TArgs>
    static bool issue(const char* what, const TArgs& args)
    {
        GameCommands::setUpdatingCompanyId(CompanyManager::getControllingId());
        const bool ok = GameCommands::doCommand(args, GameCommands::Flags::apply | GameCommands::Flags::noErrorWindow) != GameCommands::kFailure;
        Logging::info("FILM: tick {} {} {}", ScenarioManager::getScenarioTicks(), what, ok ? "ok" : "FAILED");
        return ok;
    }

    static GameCommands::TrackPlacementArgs piece(const Plan& plan, int i)
    {
        const auto dir = kRotationOffset[plan.rotation];
        GameCommands::TrackPlacementArgs args;
        args.pos = plan.first + Pos3(static_cast<coord_t>(dir.x * i), static_cast<coord_t>(dir.y * i), 0);
        args.rotation = plan.rotation;
        args.trackId = 0;
        args.mods = 0;
        args.unkFlags = 0;
        args.bridge = 0xFF;
        args.trackObjectId = plan.trackObject;
        args.unk = false;
        return args;
    }

    static std::string nameOf(uint16_t object)
    {
        std::string name(ObjectManager::getHeader(LoadedObjectHandle{ ObjectType::vehicle, object }).getName());
        name.erase(name.find_last_not_of(' ') + 1);
        return name;
    }

    // OPENLOCO_FILM_TRAIN=<object>,<object>,...: engine and cars. Only what the company may build and
    // what runs on bare track (no overhead line needed); the log lists the choice.
    static std::vector<uint16_t> findStock()
    {
        std::vector<uint16_t> usable;
        std::string names;
        const auto* company = CompanyManager::get(CompanyManager::getControllingId());
        for (uint16_t i = 0; i < ObjectManager::getMaxObjects(ObjectType::vehicle); i++)
        {
            const auto* object = ObjectManager::get<VehicleObject>(i);
            if (object == nullptr || object->mode != TransportMode::rail || object->numTrackExtras != 0 || object->trackType == 0xFF
                || !company->isVehicleIndexUnlocked(static_cast<uint8_t>(i)))
            {
                continue;
            }
            usable.push_back(i);
            names += fmt::format("{}({}/{}) ", nameOf(i), object->power, object->trackType);
        }
        Logging::info("FILM: stock (power/track): {}", names);
        std::vector<uint16_t> stock;
        const char* wanted = std::getenv("OPENLOCO_FILM_TRAIN");
        std::stringstream list(wanted != nullptr ? wanted : "");
        for (std::string name; std::getline(list, name, ',');)
        {
            for (const auto i : usable)
            {
                if (nameOf(i) == name)
                {
                    stock.push_back(i);
                }
            }
        }
        if (stock.empty())
        {
            for (const auto i : usable)
            {
                if (ObjectManager::get<VehicleObject>(i)->power > 0)
                {
                    stock.push_back(i);
                    break;
                }
            }
        }
        return stock;
    }

    static int housesAround(Pos2 centre)
    {
        int houses = 0;
        const auto middle = toTileSpace(centre);
        for (int y = -9; y <= 9; y++)
        {
            for (int x = -9; x <= 9; x++)
            {
                const TilePos2 tile(middle.x + x, middle.y + y);
                if (!validCoords(tile))
                {
                    continue;
                }
                for (auto& element : TileManager::get(tile))
                {
                    houses += element.as<BuildingElement>() != nullptr ? 1 : 0;
                }
            }
        }
        return houses;
    }

    // A flat free line next to a town: the one with the most houses in view.
    static std::optional<Plan> findLine(uint8_t trackObject)
    {
        std::optional<Plan> best;
        int bestHouses = -1;
        GameCommands::setUpdatingCompanyId(CompanyManager::getControllingId());
        for (const auto& town : TownManager::towns())
        {
            for (int dy = -22; dy <= 22; dy++)
            {
                for (int dx = -22; dx <= 22; dx++)
                {
                    const Pos2 start(static_cast<coord_t>((town.x & ~31) + dx * kTileSize), static_cast<coord_t>((town.y & ~31) + dy * kTileSize));
                    if (!validCoords(start))
                    {
                        continue;
                    }
                    const auto z = TileManager::getHeight(start).landHeight;
                    for (uint8_t rotation = 0; rotation < 2; rotation++)
                    {
                        Plan plan{ 0, Pos3(start, z), rotation, trackObject };
                        bool free = true;
                        // Bare flat ground first: that is cheap and rules out most places.
                        for (int i = 0; i < kPieces && free; i++)
                        {
                            const auto at = piece(plan, i).pos;
                            free = validCoords(Pos2(at.x, at.y)) && TileManager::getHeight(Pos2(at.x, at.y)).landHeight == z
                                && TileManager::get(Pos2(at.x, at.y)).size() == 1;
                        }
                        for (int i = 0; i < kPieces && free; i++)
                        {
                            const auto args = piece(plan, i);
                            free = GameCommands::doCommand(args, GameCommands::Flags::noErrorWindow) != GameCommands::kFailure;
                        }
                        if (!free)
                        {
                            continue;
                        }
                        const auto middle = piece(plan, kPieces / 2).pos;
                        if (const auto houses = housesAround(Pos2(middle.x, middle.y)); houses > bestHouses)
                        {
                            bestHouses = houses;
                            best = plan;
                        }
                    }
                }
            }
        }
        Logging::info("FILM: best line has {} houses around it", bestHouses);
        return best;
    }

    static void look(const Plan& plan)
    {
        auto* main = Ui::WindowManager::getMainWindow();
        if (main == nullptr)
        {
            return;
        }
        // The save was left following a train.
        Ui::Windows::Main::viewportFocusOnEntity(*main, EntityId::null);
        main->viewportZoomSet(0, false);
        const auto a = piece(plan, kPieces / 2 - 1).pos;
        const auto b = piece(plan, kPieces / 2).pos;
        main->viewportCentreOnTile(Pos3((a.x + b.x) / 2, (a.y + b.y) / 2, a.z));
    }

    static void sendTrain(const Plan& plan)
    {
        // The query says yes to any track, only the real command checks the room behind the front:
        // four long vehicles need about seven pieces.
        for (int i = 9; i < kPieces / 2; i++)
        {
            for (const uint16_t flip : { uint16_t{ 0 }, uint16_t{ 1 << 2 } })
            {
                GameCommands::VehiclePlacementArgs place{};
                place.pos = piece(plan, i).pos;
                place.trackAndDirection = plan.rotation;
                place.trackProgress = 8;
                place.head = _newTrain;
                place.convertGhost = false;
                if (flip != 0)
                {
                    const auto& track = TrackData::getUnkTrack(place.trackAndDirection);
                    place.pos += track.pos;
                    if (track.rotationEnd < 12)
                    {
                        place.pos -= Pos3{ kRotationOffset[track.rotationEnd], 0 };
                    }
                    place.trackAndDirection ^= flip;
                }
                if (issue("place the train", place))
                {
                    return;
                }
            }
        }
    }

    static void act(bool isHost, uint32_t offset)
    {
        const auto& plan = *_plan;
        // The host lays from one end, the client from the other, half a piece later.
        while (_nextPiece < kPieces / 2 && offset >= kFirstPiece + _nextPiece * kPieceTicks + (isHost ? 0 : kPieceTicks / 2))
        {
            issue("track", piece(plan, isHost ? _nextPiece : kPieces - 1 - _nextPiece));
            _nextPiece++;
        }
        const auto step = [offset](int number, uint32_t at) { return _nextStep == number && offset >= at; };
        if (step(0, 40))
        {
            _nextStep++;
            Ui::Windows::Construction::openWithFlags(plan.trackObject);
            if (isHost)
            {
                sendChatMessage("Meet you in the middle?");
            }
        }
        if (step(1, 90))
        {
            _nextStep++;
            if (!isHost)
            {
                sendChatMessage("On my way!");
            }
        }
        // The train is bought car by car while the track still grows, so it is ready on time.
        // In a network game a bought train only exists some ticks later, on both machines.
        if (isHost && _bought == 1 && _newTrain == EntityId::null)
        {
            for (auto* head : VehicleManager::VehicleList())
            {
                if (std::find(_before.begin(), _before.end(), head->id) == _before.end() && head->owner == CompanyManager::getControllingId())
                {
                    _newTrain = head->id;
                    Logging::info("FILM: the new train is {}", enumValue(_newTrain));
                }
            }
        }
        if (isHost && _bought < _stock.size() && offset >= kFirstPiece + 20 + _bought * 20 && (_bought == 0 || _newTrain != EntityId::null))
        {
            if (_bought == 0)
            {
                for (auto* head : VehicleManager::VehicleList())
                {
                    _before.push_back(head->id);
                }
            }
            GameCommands::VehicleCreateArgs create{};
            create.vehicleId = _newTrain;
            create.vehicleType = _stock[_bought];
            issue("buy", create);
            _bought++;
        }
        if (step(2, kTrain - 30))
        {
            _nextStep++;
            Ui::WindowManager::close(Ui::WindowType::construction);
        }
        if (step(3, kTrain))
        {
            _nextStep++;
            if (isHost)
            {
                sendTrain(plan);
            }
        }
        if (step(4, kTrain + 20))
        {
            _nextStep++;
            if (isHost)
            {
                GameCommands::VehicleChangeRunningModeArgs start{};
                start.head = _newTrain;
                start.mode = GameCommands::VehicleChangeRunningModeArgs::Mode::startVehicle;
                issue("start the train", start);
            }
        }
        if (step(5, kTrain + 160))
        {
            _nextStep++;
            if (!isHost)
            {
                sendChatMessage("It works!");
            }
        }
        if (step(6, kTrain + 270))
        {
            _nextStep++;
            // Free ground beside the line, so that the pin is easy to see.
            const auto side = kRotationOffset[(plan.rotation + 1) & 3];
            const auto at = piece(plan, 15).pos + Pos3(static_cast<coord_t>(side.x * 3), static_cast<coord_t>(side.y * 3), 0);
            if (isHost)
            {
                sendMapPing(at.x + 16, at.y + 16);
            }
        }
    }

    void onChatMessage(std::string_view message)
    {
        if (folder() == nullptr || !message.starts_with("SELFTEST film "))
        {
            return;
        }
        const std::string line(message);
        if (SceneManager::isNetworkHost())
        {
            if (line == "SELFTEST film ready")
            {
                _asked = true;
            }
            return;
        }
        unsigned start = 0;
        int x = 0, y = 0, z = 0, rotation = 0, track = 0;
        if (std::sscanf(line.c_str(), "SELFTEST film plan %u %d %d %d %d %d", &start, &x, &y, &z, &rotation, &track) == 6)
        {
            _plan = Plan{ start, Pos3(static_cast<coord_t>(x), static_cast<coord_t>(y), static_cast<coord_t>(z)),
                static_cast<uint8_t>(rotation), static_cast<uint8_t>(track) };
        }
    }

    // Two still pictures for the start page: the title screen, and in a single player game the open
    // disk menu.
    static void takeStill()
    {
        static uint32_t frames = 0;
        const bool isTitle = SceneManager::isTitleMode();
        frames++;
        if (frames == 150 && !isTitle)
        {
            if (auto* bar = Ui::WindowManager::find(Ui::WindowType::topToolbar); bar != nullptr)
            {
                bar->callOnMouseDown(0, bar->widgets[0].id);
            }
        }
        if (frames == 160)
        {
            Ui::saveScreenshotTo((fs::path(folder()) / (isTitle ? "title.png" : "menu.png")).u8string());
            Logging::info("FILM: still picture done");
        }
    }

    void update()
    {
        if (folder() == nullptr)
        {
            return;
        }
        if (SceneManager::isTitleMode() || !SceneManager::isNetworked())
        {
            takeStill();
            return;
        }
        if (!isConnected())
        {
            return;
        }
        const bool isHost = SceneManager::isNetworkHost();
        const auto tick = ScenarioManager::getScenarioTicks();
        if (!_plan.has_value())
        {
            if (!isHost)
            {
                if (_readyAt == 0 || tick + 1000 < _readyAt)
                {
                    _readyAt = tick + 80;
                }
                else if (!_asked && tick >= _readyAt)
                {
                    _asked = true;
                    sendChatMessage("SELFTEST film ready");
                }
                return;
            }
            if (!_asked)
            {
                return;
            }
            _asked = false;
            _stock = findStock();
            const auto line = !_stock.empty() ? findLine(ObjectManager::get<VehicleObject>(_stock.front())->trackType) : std::nullopt;
            if (!line.has_value())
            {
                Logging::error("FILM: no {} found", _stock.empty() ? "train" : "free line");
                return;
            }
            _plan = line;
            _plan->start = tick + 500;
            sendChatMessage(fmt::format("SELFTEST film plan {} {} {} {} {} {}", _plan->start, _plan->first.x, _plan->first.y,
                _plan->first.z, _plan->rotation, _plan->trackObject));
        }
        if (tick < _plan->start)
        {
            if (tick + 100 >= _plan->start)
            {
                look(*_plan);
            }
            return;
        }
        const auto offset = tick - _plan->start;
        if (offset > kEnd)
        {
            if (_written != 0)
            {
                Logging::info("FILM: done, {} pictures", _written);
                _written = 0;
            }
            return;
        }
        act(isHost, offset);
        look(*_plan);
        Gfx::invalidateScreen();
        if (offset >= _nextFrame)
        {
            _nextFrame = offset + kFrameTicks;
            const auto path = fs::path(folder()) / fmt::format("{}_{:04}.png", isHost ? "host" : "guest", offset);
            Ui::saveScreenshotTo(path.u8string());
            _written++;
        }
    }
}
