#include "Showcase.h"
#include "World/CompanyManager.h"
#include "World/IndustryManager.h"
#include "World/StationManager.h"
#include "World/TownManager.h"
#include "CommandLine.h"
#include "Entities/EntityManager.h"
#include "Environment.h"
#include "GameCommands/Airports/CreateAirport.h"
#include "GameCommands/Buildings/CreateBuilding.h"
#include "GameCommands/Docks/CreatePort.h"
#include "GameCommands/GameCommands.h"
#include "Graphics/Gfx.h"
#include "Graphics/VehicleLamps.h"
#include "LampTrack.h"
#include "Logging.h"
#include "Map/BuildingElement.h"
#include "Map/RoadElement.h"
#include "Map/StationElement.h"
#include "Map/TileManager.h"
#include "Map/TrackElement.h"
#include "Map/TreeElement.h"
#include "Objects/BuildingObject.h"
#include "Objects/ObjectIndex.h"
#include "Objects/CargoObject.h"
#include "Objects/ObjectManager.h"
#include "Objects/VehicleObject.h"
#include "SceneManager.h"
#include "Ui/Cinema.h"
#include "Ui/Screenshot.h"
#include "Ui/Window.h"
#include "Ui/WindowManager.h"
#include "Ui/Windows/ToolbarTopCommon.h"
#include "Vehicles/Vehicle.h"
#include "Vehicles/Vehicle2.h"
#include "Vehicles/VehicleBody.h"
#include "Vehicles/VehicleBogie.h"
#include "Vehicles/VehicleHead.h"
#include "Vehicles/VehicleManager.h"
#include "Viewport.hpp"
#include <OpenLoco/Core/Numerics.hpp>
#include <SDL3/SDL_keycode.h>
#include <algorithm>
#include <fmt/format.h>
#include <fstream>
#include "Effects/ExhaustEffect.h"
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

using namespace OpenLoco::Diagnostics;

namespace OpenLoco::Showcase
{
    // Frames to wait after the world is up, so the first full draw has happened.
    static constexpr int kSettleFrames = 40;

    static int _frames = 0;
    static bool _done = false;

    static std::string_view trimmed(std::string_view name)
    {
        while (!name.empty() && (name.back() == ' ' || name.back() == '\0'))
        {
            name.remove_suffix(1);
        }
        return name;
    }

    static std::optional<uint8_t> findLoaded(std::string_view name, ObjectType type = ObjectType::building)
    {
        for (uint8_t i = 0; i < ObjectManager::getMaxObjects(type); i++)
        {
            if (ObjectManager::getAny({ type, i }) == nullptr)
            {
                continue;
            }
            if (trimmed(ObjectManager::getHeader(LoadedObjectHandle{ type, i }).getName()) == name)
            {
                return i;
            }
        }
        return std::nullopt;
    }

    // Same steps as the in-game object selection (and ModSupport::addInstalledVehicleMods):
    // start from what the scenario has, add the object, load.
    static std::optional<uint8_t> loadIntoScenario(std::string_view name, ObjectType type = ObjectType::building)
    {
        if (auto id = findLoaded(name, type))
        {
            Logging::info("SHOWCASE: '{}' is already part of this scenario (building object {})", name, *id);
            return id;
        }
        std::optional<ObjectHeader> header;
        for (const auto& pair : ObjectManager::getAvailableObjects(type))
        {
            if (trimmed(pair.object._header.getName()) == name)
            {
                header = pair.object._header;
                break;
            }
        }
        if (!header)
        {
            Logging::error("SHOWCASE: no building object '{}' in the object index - is the .dat in the objects folder, and does the game list it under Mods verwalten?", name);
            return std::nullopt;
        }

        auto& selection = ObjectManager::prepareSelectionList(true);
        const bool selected = selection.selectObject(ObjectManager::SelectObjectModes::defaultSelect, *header);
        if (selected)
        {
            ObjectManager::unloadUnselectedSelectionListObjects(selection.objectFlags);
            ObjectManager::loadSelectionListObjects(selection.objectFlags);
            ObjectManager::reloadAll();
            ObjectManager::freeTemporaryObject();
        }
        ObjectManager::freeSelectionList();
        if (!selected)
        {
            Logging::error("SHOWCASE: '{}' could not be added (building object limit reached?)", name);
            return std::nullopt;
        }
        auto id = findLoaded(name, type);
        Logging::info("SHOWCASE: '{}' added to the scenario as building object {}", name, id ? static_cast<int>(*id) : -1);
        return id;
    }

    static bool place(uint8_t type, uint8_t variation, uint8_t rotation, Colour colour, const World::TilePos2& tile, bool apply)
    {
        if (!World::validCoords(tile))
        {
            return false;
        }
        const auto pos2 = World::toWorldSpace(tile);
        GameCommands::BuildingPlacementArgs args;
        args.pos = World::Pos3(pos2.x, pos2.y, World::TileManager::getHeight(pos2).landHeight);
        args.rotation = rotation;
        args.type = type;
        args.variation = variation;
        args.colour = colour;
        args.buildImmediately = true;
        GameCommands::setUpdatingCompanyId(CompanyId::neutral);
        const uint8_t flags = apply ? GameCommands::Flags::apply : 0;
        return GameCommands::doCommand(args, flags) != GameCommands::kFailure;
    }

    // Test pictures of an airport or dock that no saved game has: loads the object and builds it on the
    // first site the game accepts, starting at the middle of the map.
    static std::optional<World::TilePos2> buildStation(ObjectType type, std::string_view name)
    {
        const auto id = loadIntoScenario(name, type);
        if (!id)
        {
            return std::nullopt;
        }
        GameCommands::setUpdatingCompanyId(CompanyManager::getControllingId());
        const uint8_t flags = GameCommands::Flags::apply | GameCommands::Flags::noErrorWindow | GameCommands::Flags::noPayment;
        const auto attempt = [&](auto args, const World::TilePos2& tile, coord_t z, uint8_t rotation) {
            args.pos = World::Pos3(World::toWorldSpace(tile).x, World::toWorldSpace(tile).y, z);
            args.rotation = rotation;
            args.type = *id;
            return GameCommands::doCommand(args, flags) != GameCommands::kFailure;
        };
        const auto hasTreeNear = [](int cx, int cy) {
            for (int y = cy - 5; y <= cy + 5; y++)
            {
                for (int x = cx - 5; x <= cx + 5; x++)
                {
                    for (auto& el : World::TileManager::get(World::TilePos2(x, y)))
                    {
                        if (el.as<World::TreeElement>() != nullptr)
                        {
                            return true;
                        }
                    }
                }
            }
            return false;
        };
        for (int ring = 0; ring < 180; ring++)
        {
            for (int i = 0; i < std::max(1, ring * 8); i++)
            {
                const int side = ring == 0 ? 0 : i / (ring * 2);
                const int along = ring == 0 ? 0 : i % (ring * 2) - ring;
                const int x = 192 + (side == 0 ? along : side == 1 ? ring : side == 2 ? -along : -ring);
                const int y = 192 + (side == 0 ? -ring : side == 1 ? along : side == 2 ? ring : -along);
                const World::TilePos2 tile(x, y);
                if (x < 12 || y < 12 || x > World::kMapColumns - 12 || y > World::kMapRows - 12)
                {
                    continue;
                }
                if (hasTreeNear(x, y))
                {
                    continue; // it would hide the building in the picture
                }
                const auto height = World::TileManager::getHeight(World::toWorldSpace(tile));
                for (uint8_t rotation = 0; rotation < 4; rotation++)
                {
                    const bool built = type == ObjectType::dock ? attempt(GameCommands::PortPlacementArgs{}, tile, height.landHeight, rotation) || (height.waterHeight != 0 && attempt(GameCommands::PortPlacementArgs{}, tile, height.waterHeight, rotation))
                                                                : height.waterHeight == 0 && attempt(GameCommands::AirportPlacementArgs{}, tile, height.landHeight, rotation);
                    if (built)
                    {
                        Logging::info("LIGHTSHOT: built {} at {},{} rotation {}", name, x, y, rotation);
                        return tile;
                    }
                }
            }
        }
        Logging::info("LIGHTSHOT: no site for {}", name);
        return std::nullopt;
    }

    static void run(std::string_view name)
    {
        const auto type = loadIntoScenario(name);
        if (!type)
        {
            return;
        }
        const auto* obj = ObjectManager::get<BuildingObject>(*type);
        const bool large = obj->hasFlags(BuildingObjectFlags::largeTile);
        const int32_t spacing = large ? 3 : 2;
        const int32_t rows = obj->numVariations;
        const int32_t cols = 4;
        // Towns pick the remap colour at random from the object's colour mask, so show them
        // all: row v gets the v-th allowed colour (round robin). Black in the mask means black
        // roofs in the game - easy to miss in a preview drawn in one colour only.
        std::vector<Colour> allowed;
        for (uint8_t c = 0; c < 32; c++)
        {
            if (obj->colours & (1U << c))
            {
                allowed.push_back(static_cast<Colour>(c));
            }
        }
        if (allowed.empty())
        {
            allowed.push_back(Colour::black);
        }
        const auto rowColour = [&](int32_t v) { return allowed[v % allowed.size()]; };

        auto* main = Ui::WindowManager::getMainWindow();
        const auto centre = World::toTileSpace(main->viewports[0]->getCentreMapPosition());

        // A grid: one row per variation, one column per rotation, so the sheet reads like the
        // preview the object was drawn from. Search outwards from the view centre for the
        // first spot where every piece can be built.
        std::optional<World::TilePos2> origin;
        for (int32_t radius = 0; radius < 40 && !origin; radius++)
        {
            for (int32_t dy = -radius; dy <= radius && !origin; dy++)
            {
                for (int32_t dx = -radius; dx <= radius && !origin; dx++)
                {
                    if (std::max(std::abs(dx), std::abs(dy)) != radius)
                    {
                        continue;
                    }
                    const World::TilePos2 candidate(centre.x + dx, centre.y + dy);
                    bool fits = true;
                    for (int32_t v = 0; v < rows && fits; v++)
                    {
                        for (int32_t r = 0; r < cols && fits; r++)
                        {
                            fits = place(*type, v, r, rowColour(v), candidate + World::TilePos2(r * spacing, v * spacing), false);
                        }
                    }
                    if (fits)
                    {
                        origin = candidate;
                    }
                }
            }
        }
        if (!origin)
        {
            Logging::error("SHOWCASE: no free land for {}x{} buildings near the view centre - try another save or move the view", rows, cols);
            return;
        }

        int placed = 0;
        for (int32_t v = 0; v < rows; v++)
        {
            for (int32_t r = 0; r < cols; r++)
            {
                if (place(*type, v, r, rowColour(v), *origin + World::TilePos2(r * spacing, v * spacing), true))
                {
                    placed++;
                }
            }
        }
        std::string colours;
        for (const auto c : allowed)
        {
            colours += " " + std::to_string(static_cast<int>(c));
        }
        Logging::info("SHOWCASE: built {} of {} ({} variations x 4 rotations) at tile ({}, {}), colour mask {:#x}, colours by row:{}", placed, rows * cols, rows, origin->x, origin->y, obj->colours, colours);

        const auto middle = World::toWorldSpace(*origin + World::TilePos2((cols - 1) * spacing / 2, (rows - 1) * spacing / 2));
        main->viewportCentreOnTile(World::Pos3(middle.x, middle.y, World::TileManager::getHeight(middle).landHeight));
        main->viewportZoomSet(0, false);
        main->invalidate();
        Ui::triggerScreenshotCountdown(10, Ui::ScreenshotType::regular);
        Logging::info("SHOWCASE: screenshot follows (screenshots folder)");
    }

    static int _lightshotFrames = 0;
    static int _lightshotWritten = 0;
    static EntityId _followed = EntityId::null;
    static bool _lightshotDone = false;
    static int _tourFrames = 0;
    static std::optional<std::pair<int16_t, int16_t>> _jumpedView; // where a jump: test went
    static World::Pos3 _staticCentre{};
    static int _tourFollow = 0;
    static bool _clipStarted = false;

    // v4.13 beta 4: OPENLOCO_LIGHTSHOT_MODEL names a model the save has no train of - then the
    // lead car of the chosen train is drawn as that model instead (objects loaded on the fly).
    // Only for looking at lamps: the run is never saved, and the bogies keep their old speed.
    static std::optional<ObjectHeader> availableVehicle(std::string_view name)
    {
        for (const auto& pair : ObjectManager::getAvailableObjects(ObjectType::vehicle))
        {
            auto n = pair.object._header.getName();
            while (!n.empty() && (n.back() == ' ' || n.back() == 0))
            {
                n.remove_suffix(1);
            }
            if (n == name)
            {
                return pair.object._header;
            }
        }
        return std::nullopt;
    }

    static int componentCount(const Vehicles::Car& car)
    {
        int n = 0;
        for ([[maybe_unused]] auto& comp : car)
        {
            n++;
        }
        return n;
    }

    // Number of car components of a model, loading it for a moment if the save has not.
    static int modelComponents(const ObjectHeader& header)
    {
        if (auto handle = ObjectManager::findObjectHandle(header))
        {
            const auto* obj = ObjectManager::get<VehicleObject>(handle->id);
            return obj != nullptr ? obj->numCarComponents : 0;
        }
        if (!ObjectManager::loadTemporaryObject(header))
        {
            return 0;
        }
        const auto* obj = reinterpret_cast<const VehicleObject*>(ObjectManager::getTemporaryObject());
        const int n = obj != nullptr ? obj->numCarComponents : 0;
        ObjectManager::freeTemporaryObject();
        return n;
    }

    static bool dressLeadCar(Vehicles::Vehicle& train, const ObjectHeader& header)
    {
        auto handle = ObjectManager::findObjectHandle(header);
        if (!handle)
        {
            if (!ObjectManager::load(header))
            {
                return false;
            }
            ObjectManager::reloadAll();
            handle = ObjectManager::findObjectHandle(header);
            if (!handle)
            {
                return false;
            }
        }
        const auto* obj = ObjectManager::get<VehicleObject>(handle->id);
        if (obj == nullptr || train.cars.firstCar.body == nullptr)
        {
            return false;
        }
        uint8_t i = 0;
        for (auto& part : train.cars.firstCar)
        {
            if (i >= obj->numCarComponents || part.body == nullptr)
            {
                break;
            }
            const auto& comp = obj->carComponents[i];
            part.body->objectId = handle->id;
            part.body->bodyIndex = i;
            auto spriteType = comp.bodySpriteInd;
            part.body->var_38 &= ~Vehicles::Flags38::isReversed;
            if (spriteType != SpriteIndex::null && (spriteType & SpriteIndex::isReversed))
            {
                part.body->var_38 |= Vehicles::Flags38::isReversed;
                spriteType &= ~SpriteIndex::isReversed;
            }
            part.body->objectSpriteType = spriteType;
            if (spriteType != SpriteIndex::null)
            {
                part.body->spriteWidth = obj->bodySprites[spriteType].width;
                part.body->spriteHeightNegative = obj->bodySprites[spriteType].heightNegative;
                part.body->spriteHeightPositive = obj->bodySprites[spriteType].heightPositive;
            }
            for (auto* bogie : { part.front, part.back })
            {
                if (bogie != nullptr)
                {
                    bogie->objectId = handle->id;
                    bogie->bodyIndex = i;
                    bogie->objectSpriteType = bogie == part.front ? comp.frontBogieSpriteInd : comp.backBogieSpriteInd;
                }
            }
            i++;
        }
        return true;
    }

    // OPENLOCO_LIGHTSHOT_LOAD=<cargo object>:<pictures per ton>[:<first picture>] (26.12.2026) counts the
    // load of the followed vehicle up ton by ton, from empty to full, to look at the fill stages of the
    // sharp world.
    // Every clip also notes per picture what the vehicle really carries (load.txt: picture, quantity,
    // capacity, cargo). Tool runs only; such a run is never saved.
    static void stageLoad(Vehicles::VehicleBody& body, int32_t picture)
    {
        const char* env = std::getenv("OPENLOCO_LIGHTSHOT_LOAD");
        if (env == nullptr || *env == '\0')
        {
            return;
        }
        const std::string_view text(env);
        const auto colon = text.find(':');
        const auto name = text.substr(0, colon);
        const int32_t perTon = colon == std::string_view::npos ? 10 : std::max(1, std::atoi(env + colon + 1));
        const auto second = colon == std::string_view::npos ? colon : text.find(':', colon + 1);
        const int32_t first = second == std::string_view::npos ? 0 : std::atoi(env + second + 1);
        const auto* obj = ObjectManager::get<VehicleObject>(body.objectId);
        for (LoadedObjectId i = 0; obj != nullptr && i < ObjectManager::getMaxObjects(ObjectType::cargo); i++)
        {
            if (ObjectManager::get<CargoObject>(i) == nullptr)
            {
                continue;
            }
            const auto objectName = ObjectManager::getHeader({ ObjectType::cargo, i }).getName();
            if (objectName.substr(0, objectName.find(' ')) != name)
            {
                continue;
            }
            body.primaryCargo.type = static_cast<uint8_t>(i);
            body.primaryCargo.maxQty = obj->maxCargo[0];
            body.primaryCargo.qty = static_cast<uint8_t>(std::clamp<int32_t>((picture - first) / perTon, 0, obj->maxCargo[0]));
            body.updateCargoSprite();
            return;
        }
    }

    // Vehicles that carry a part load right now, for pictures of the fill stages in real play.
    static void logPartLoads()
    {
        for (auto* head : VehicleManager::VehicleList())
        {
            Vehicles::Vehicle train(*head);
            for (auto& car : train.cars)
            {
                for (auto& part : car)
                {
                    const auto* obj = part.body != nullptr ? ObjectManager::get<VehicleObject>(part.body->objectId) : nullptr;
                    if (obj == nullptr || head->vehicleType != VehicleType::truck || part.body->primaryCargo.qty == 0 || part.body->primaryCargo.qty >= part.body->primaryCargo.maxQty)
                    {
                        continue;
                    }
                    Logging::info("LIGHTSHOT: part load, train {} {} {}/{}", enumValue(head->id), ObjectManager::getHeader({ ObjectType::vehicle, part.body->objectId }).getName(), part.body->primaryCargo.qty, part.body->primaryCargo.maxQty);
                }
            }
        }
    }

    static void noteLoad(const Vehicles::VehicleBody& body, const fs::path& folder, int32_t picture)
    {
        const auto& cargo = body.primaryCargo;
        const bool known = cargo.type != 0xFF && ObjectManager::get<CargoObject>(cargo.type) != nullptr;
        std::ofstream file(folder / "load.txt", picture == 0 ? std::ios::trunc : std::ios::app);
        file << fmt::format("{} {} {} {}\n", picture, cargo.qty, cargo.maxQty, known ? ObjectManager::getHeader({ ObjectType::cargo, cargo.type }).getName() : "-");
    }

    // OPENLOCO_HOUSE_COUNT=1 (28.12.2026): the log lists which houses stand in each town and how often.
    static void countHouses()
    {
        std::map<int, std::map<std::string, int>> byTown;
        for (int y = 1; y < World::kMapRows - 1; y++)
        {
            for (int x = 1; x < World::kMapColumns - 1; x++)
            {
                for (auto& el : World::TileManager::get(World::TilePos2(x, y)))
                {
                    const auto* building = el.as<World::BuildingElement>();
                    if (building == nullptr || building->sequenceIndex() != 0 || building->isGhost())
                    {
                        continue;
                    }
                    const auto town = TownManager::getClosestTownAndDensity(World::toWorldSpace(World::TilePos2(x, y)));
                    const auto name = std::string(ObjectManager::getHeader({ ObjectType::building, building->objectId() }).getName());
                    byTown[town ? enumValue(town->first) : -1][name]++;
                }
            }
        }
        for (const auto& [town, houses] : byTown)
        {
            int all = 0;
            std::vector<std::pair<int, std::string>> list;
            for (const auto& [name, n] : houses)
            {
                all += n;
                list.emplace_back(n, name);
            }
            std::sort(list.rbegin(), list.rend());
            std::string text;
            for (const auto& [n, name] : list)
            {
                text += fmt::format(" {}={}", name, n);
            }
            Logging::info("HOUSES: town {} size {} houses {} kinds {}:{}", town, town < 0 ? -1 : static_cast<int>(TownManager::get(static_cast<TownId>(town))->size), all, houses.size(), text);
        }
    }

    // OPENLOCO_LIGHTSHOT_TOWN=<n> (28.12.2026): looks at the n-th largest town (0 = the largest)
    // instead of the vehicle, for the street lamps and lit windows.
    static std::optional<World::Pos3> townView()
    {
        if (static bool counted = false; !counted && std::getenv("OPENLOCO_HOUSE_COUNT") != nullptr)
        {
            counted = true;
            countHouses();
        }
        // OPENLOCO_LIGHTSHOT_INDUSTRY=<object name>: the first industry of that kind; the log lists them.
        if (const char* wanted = std::getenv("OPENLOCO_LIGHTSHOT_INDUSTRY"); wanted != nullptr && *wanted != 0)
        {
            static bool listed = false;
            std::optional<World::Pos3> found;
            for (const auto& industry : IndustryManager::industries())
            {
                const auto name = std::string(ObjectManager::getHeader(LoadedObjectHandle{ ObjectType::industry, industry.objectId }).getName());
                if (!listed)
                {
                    Logging::info("LIGHTSHOT: industry {} at {} {}", name, industry.x, industry.y);
                }
                if (!found && name.starts_with(wanted))
                {
                    const World::Pos2 at(industry.x, industry.y);
                    found = World::Pos3(at.x, at.y, World::TileManager::getHeight(at).landHeight);
                }
            }
            listed = true;
            return found;
        }
        // OPENLOCO_LIGHTSHOT_FIND=<crossing|signal|bridge|roadbridge|station|roadstation|curve|tunnel>:<n>: the n-th
        // place with one, at least 14 tiles apart and no house in front of it (seen with
        // house:<OBJECT NAME>:<n> looks at the n-th building of that kind instead, wherever it stands;
        // OPENLOCO_LIGHTSHOT_ROTATE=0), for looking at the pictures of tracks and roads.
        // airport:<OBJECT NAME>:<n> and dock:<OBJECT NAME>:<n> look at the middle of the n-th one of that kind.
        if (const char* wanted = std::getenv("OPENLOCO_LIGHTSHOT_FIND"); wanted != nullptr && *wanted != 0)
        {
            static const auto best = [what = std::string(wanted)]() {
                const auto kind = what.substr(0, what.find(':'));
                if (kind == "house")
                {
                    const auto rest = what.substr(std::min(what.size(), what.find(':') + 1));
                    const auto name = rest.substr(0, rest.find(':'));
                    int left = rest.find(':') == std::string::npos ? 0 : std::atoi(rest.c_str() + rest.find(':') + 1);
                    for (int y = 12; y < World::kMapRows - 12; y++)
                    {
                        for (int x = 12; x < World::kMapColumns - 12; x++)
                        {
                            for (auto& el : World::TileManager::get(World::TilePos2(x, y)))
                            {
                                const auto* building = el.as<World::BuildingElement>();
                                if (building != nullptr && building->sequenceIndex() == 0 && ObjectManager::getHeader({ ObjectType::building, building->objectId() }).getName() == name && left-- == 0)
                                {
                                    return World::TilePos2(x, y);
                                }
                            }
                        }
                    }
                    Logging::info("LIGHTSHOT: no {} on this map", name);
                    return World::TilePos2(192, 192);
                }
                if (kind == "airport" || kind == "dock")
                {
                    const auto rest = what.substr(std::min(what.size(), what.find(':') + 1));
                    const auto name = rest.substr(0, rest.find(':'));
                    const size_t number = rest.find(':') == std::string::npos ? 0 : std::atoi(rest.c_str() + rest.find(':') + 1);
                    const auto type = kind == "dock" ? ObjectType::dock : ObjectType::airport;
                    std::map<StationId, std::vector<World::TilePos2>> tiles;
                    for (int y = 1; y < World::kMapRows - 1; y++)
                    {
                        for (int x = 1; x < World::kMapColumns - 1; x++)
                        {
                            for (auto& el : World::TileManager::get(World::TilePos2(x, y)))
                            {
                                const auto* station = el.as<World::StationElement>();
                                if (station != nullptr && station->stationType() == (kind == "dock" ? StationType::docks : StationType::airport)
                                    && ObjectManager::getHeader({ type, station->objectId() }).getName() == name)
                                {
                                    tiles[station->stationId()].emplace_back(x, y);
                                }
                            }
                        }
                    }
                    Logging::info("LIGHTSHOT: {} of {} {}", tiles.size(), kind, name);
                    if (number < tiles.size())
                    {
                        const auto& own = std::next(tiles.begin(), number)->second;
                        int x = 0, y = 0;
                        for (const auto& tile : own)
                        {
                            x += tile.x;
                            y += tile.y;
                        }
                        return World::TilePos2(x / static_cast<int>(own.size()), y / static_cast<int>(own.size()));
                    }
                    if (const auto site = buildStation(type, name))
                    {
                        return *site;
                    }
                    return World::TilePos2(192, 192);
                }
                const int n = what.find(':') == std::string::npos ? 0 : std::atoi(what.c_str() + what.find(':') + 1);
                const int clear = kind == "roadstation" ? 1 : 2; // stops stand between houses
                const auto isOpen = [clear](int cx, int cy) {
                    for (int y = cy; y <= cy + clear; y++)
                    {
                        for (int x = cx; x <= cx + clear; x++)
                        {
                            for (auto& el : World::TileManager::get(World::TilePos2(x, y)))
                            {
                                if (el.as<World::BuildingElement>() != nullptr)
                                {
                                    return false;
                                }
                            }
                        }
                    }
                    return true;
                };
                std::vector<World::TilePos2> chosen;
                for (int y = 12; y < World::kMapRows - 12; y++)
                {
                    for (int x = 12; x < World::kMapColumns - 12; x++)
                    {
                        bool match = false;
                        for (auto& el : World::TileManager::get(World::TilePos2(x, y)))
                        {
                            const auto* track = el.as<World::TrackElement>();
                            const auto* road = el.as<World::RoadElement>();
                            match = match || (track != nullptr && ((kind == "signal" && track->hasSignal()) || (kind == "bridge" && track->hasBridge()) || (kind == "station" && track->hasStationElement()) || (kind == "curve" && track->trackId() >= 2 && track->trackId() <= 9)))
                                || (road != nullptr && ((kind == "crossing" && road->hasLevelCrossing()) || (kind == "roadbridge" && road->hasBridge()) || (kind == "roadstation" && road->hasStationElement())));
                        }
                        if (kind == "tunnel")
                        {
                            const auto land = [](int tx, int ty) { return World::TileManager::getHeight(World::Pos2(tx * 32 + 16, ty * 32 + 16)).landHeight; };
                            for (auto& el : World::TileManager::get(World::TilePos2(x, y)))
                            {
                                if ((el.as<World::TrackElement>() != nullptr || el.as<World::RoadElement>() != nullptr) && land(x, y) >= el.baseHeight() + 32
                                    && (land(x + 1, y) == el.baseHeight() || land(x, y + 1) == el.baseHeight()))
                                {
                                    match = true;
                                }
                            }
                        }
                        if (match && std::none_of(chosen.begin(), chosen.end(), [&](const auto& c) { return std::abs(c.x - x) + std::abs(c.y - y) < 14; }) && isOpen(x, y))
                        {
                            chosen.emplace_back(x, y);
                            Logging::info("LIGHTSHOT: {} {} at {} {}", kind, chosen.size() - 1, x, y);
                        }
                    }
                }
                return n < static_cast<int>(chosen.size()) ? chosen[n] : World::TilePos2(192, 192);
            }();
            const World::Pos2 at(best.x * 32 + 16, best.y * 32 + 16);
            return World::Pos3(at.x, at.y, World::TileManager::getHeight(at).landHeight);
        }
        // OPENLOCO_LIGHTSHOT_SHORE=<n>: the n-th best place where houses stand by the water (seen with
        // OPENLOCO_LIGHTSHOT_ROTATE=0), for the lights that mirror in it.
        if (const char* wanted = std::getenv("OPENLOCO_LIGHTSHOT_SHORE"); wanted != nullptr && *wanted != 0)
        {
            static const auto best = [n = std::atoi(wanted)]() {
                const auto isWater = [](int x, int y) {
                    const auto h = World::TileManager::getHeight(World::Pos2(x * 32 + 16, y * 32 + 16));
                    return h.waterHeight > h.landHeight;
                };
                const auto hasHouse = [](int x, int y) {
                    for (auto& el : World::TileManager::get(World::TilePos2(x, y)))
                    {
                        if (el.as<World::BuildingElement>() != nullptr)
                        {
                            return true;
                        }
                    }
                    return false;
                };
                std::vector<std::pair<int, World::TilePos2>> places;
                for (int y = 12; y < World::kMapRows - 12; y += 2)
                {
                    for (int x = 12; x < World::kMapColumns - 12; x += 2)
                    {
                        if (!isWater(x, y) || !isWater(x + 1, y + 1))
                        {
                            continue;
                        }
                        int houses = 0;
                        for (int k = 1; k <= 5; k++)
                        {
                            for (int across = -3; across <= 3; across++)
                            {
                                houses += hasHouse(x - k + across, y - k - across) ? 6 - k : 0;
                            }
                        }
                        if (houses > 0)
                        {
                            places.emplace_back(houses, World::TilePos2(x, y));
                        }
                    }
                }
                std::sort(places.begin(), places.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
                std::vector<World::TilePos2> chosen;
                for (const auto& [houses, tile] : places)
                {
                    if (std::none_of(chosen.begin(), chosen.end(), [&](const auto& c) { return std::abs(c.x - tile.x) + std::abs(c.y - tile.y) < 24; }))
                    {
                        chosen.push_back(tile);
                        Logging::info("LIGHTSHOT: shore {} at {} {}: {}", chosen.size() - 1, tile.x, tile.y, houses);
                    }
                }
                return n < static_cast<int>(chosen.size()) ? chosen[n] : World::TilePos2(192, 192);
            }();
            const World::Pos2 at(best.x * 32 + 16, best.y * 32 + 16);
            return World::Pos3(at.x, at.y, World::TileManager::getHeight(at).waterHeight);
        }
        const char* env = std::getenv("OPENLOCO_LIGHTSHOT_TOWN");
        if (env == nullptr || *env == '\0')
        {
            return std::nullopt;
        }
        std::vector<const Town*> towns;
        for (const auto& town : TownManager::towns())
        {
            towns.push_back(&town);
        }
        std::sort(towns.begin(), towns.end(), [](const Town* a, const Town* b) { return a->population > b->population; });
        const auto n = static_cast<size_t>(std::max(0, std::atoi(env)));
        if (n >= towns.size())
        {
            return std::nullopt;
        }
        const World::Pos2 pos(towns[n]->x, towns[n]->y);
        return World::Pos3(pos.x, pos.y, World::TileManager::getHeight(pos).landHeight);
    }

    static void updateLightshot(int32_t total)
    {
        if (_lightshotDone || SceneManager::isTitleMode() || SceneManager::isNetworked())
        {
            return;
        }
        auto* main = Ui::WindowManager::getMainWindow();
        if (main == nullptr || main->viewports[0] == nullptr)
        {
            return;
        }
        if (++_lightshotFrames < kSettleFrames)
        {
            return;
        }
        // OPENLOCO_LIGHTSHOT_TRAIN=none (28.12.2026): only the wanted town or building, for maps on
        // which nothing runs yet (scenarios).
        const char* noTrain = std::getenv("OPENLOCO_LIGHTSHOT_TRAIN");
        if (noTrain != nullptr && std::string_view(noTrain) == "none")
        {
            const auto view = townView();
            if (!view)
            {
                Logging::error("LIGHTSHOT: no such town or building on this map");
                _lightshotDone = true;
                return;
            }
            if (_tourFrames == 0)
            {
                const auto number = [](const char* name) { const char* env = std::getenv(name); return env != nullptr ? std::atoi(env) & 3 : 0; };
                main->viewportZoomSet(static_cast<int8_t>(number("OPENLOCO_LIGHTSHOT_ZOOM")), false);
                for (int i = number("OPENLOCO_LIGHTSHOT_ROTATE"); i > 0; i--)
                {
                    main->viewportRotateRight();
                }
            }
            main->viewportCentreOnTile(*view);
            main->invalidate();
            if (++_tourFrames < 60)
            {
                return;
            }
            const auto folder = Environment::getPathNoWarning(Environment::PathId::screenshots).parent_path() / "lightshot";
            Environment::autoCreateDirectory(folder);
            Ui::saveScreenshotTo((folder / fmt::format("frame_{:03}.png", _lightshotWritten)).u8string());
            if (++_lightshotWritten >= total)
            {
                Logging::info("LIGHTSHOT: done, {} frames in {}", _lightshotWritten, folder.u8string());
                _lightshotDone = true;
            }
            return;
        }
        if (_followed == EntityId::null)
        {
            int32_t bestSpeed = 0;
            // v4.13: OPENLOCO_LIGHTSHOT_TYPE=road follows the fastest bus/truck/tram instead,
            // =air an aircraft, =water a ship (28.12.2026).
            const char* typeEnv = std::getenv("OPENLOCO_LIGHTSHOT_TYPE");
            const std::string_view wantType = typeEnv != nullptr ? std::string_view(typeEnv) : std::string_view{ "train" };
            const auto isWantedType = [&](VehicleType type) {
                if (wantType == "road")
                {
                    return type == VehicleType::bus || type == VehicleType::truck || type == VehicleType::tram;
                }
                return type == (wantType == "air" ? VehicleType::aircraft : wantType == "water" ? VehicleType::ship : VehicleType::train);
            };
            // v4.13 beta 4: OPENLOCO_LIGHTSHOT_MODEL=<name> follows a vehicle whose lead car is
            // that model (standing ones too), to look at one model's lamps.
            const char* modelEnv = std::getenv("OPENLOCO_LIGHTSHOT_MODEL");
            const std::string_view wantModel = modelEnv != nullptr ? std::string_view(modelEnv) : std::string_view{};
            if (!wantModel.empty())
            {
                bestSpeed = -1;
            }
            // OPENLOCO_LIGHTSHOT_TRAIN=<id>: only that vehicle (e.g. one of the lamp test track,
            // whose ids the LAMPTRACK log lists).
            const char* trainEnv = std::getenv("OPENLOCO_LIGHTSHOT_TRAIN");
            const int forced = trainEnv != nullptr ? std::atoi(trainEnv) : -1;
            if (forced >= 0)
            {
                bestSpeed = -1;
            }
            std::string seen;
            for (auto* head : VehicleManager::VehicleList())
            {
                if (!isWantedType(head->vehicleType) || (forced >= 0 && enumValue(head->id) != forced))
                {
                    continue;
                }
                Vehicles::Vehicle train(*head);
                const auto speed = train.veh2->currentSpeed.getRaw();
                if (train.cars.firstCar.body == nullptr)
                {
                    continue;
                }
                auto model = ObjectManager::getHeader(LoadedObjectHandle{ ObjectType::vehicle, train.cars.firstCar.body->objectId }).getName();
                while (!model.empty() && (model.back() == ' ' || model.back() == '\0'))
                {
                    model.remove_suffix(1);
                }
                if (seen.find(std::string(model) + " ") == std::string::npos)
                {
                    seen += std::string(model) + " ";
                }
                if (!wantModel.empty() && model != wantModel)
                {
                    continue;
                }
                if (!wantModel.empty() && train.cars.firstCar.front != nullptr)
                {
                    // v5.0 HD work: every vehicle of the wanted model with its position, so one
                    // standing in the open (not between tower blocks) can be pinned with
                    // OPENLOCO_LIGHTSHOT_TRAIN.
                    const auto& p = train.cars.firstCar.front->position;
                    Logging::info("LIGHTSHOT: candidate {} {} at {} {} {}", enumValue(head->id), model, p.x, p.y, p.z);
                }
                // v4.13: only vehicles in the open - the fastest train of a save often runs in
                // a tunnel, and then the shots show nothing but the landscape above it.
                const auto* front = train.cars.firstCar.front;
                if (front == nullptr || !World::validCoords(front->position)
                    || front->position.z < World::TileManager::getHeight(front->position).landHeight)
                {
                    continue;
                }
                if (speed > bestSpeed)
                {
                    bestSpeed = speed;
                    _followed = head->id;
                }
            }
            Logging::info("LIGHTSHOT: lead models in this save: {}", seen);
            if (_followed == EntityId::null && !wantModel.empty())
            {
                // None of that model: take the fastest train in the open whose lead car has as
                // many parts as the model, and dress it up.
                const auto header = availableVehicle(wantModel);
                const int parts = header ? modelComponents(*header) : 0;
                // With OPENLOCO_LIGHTSHOT_TRAIN that train is dressed instead of the fastest one.
                for (auto* head : VehicleManager::VehicleList())
                {
                    if (forced >= 0 && enumValue(head->id) != forced)
                    {
                        continue;
                    }
                    Vehicles::Vehicle train(*head);
                    const auto* front = train.cars.firstCar.front;
                    // v5.0 HD work: with OPENLOCO_LIGHTSHOT_TYPE=road a bus is dressed as the
                    // wanted bus model (LEOP1, CLASSIC: no save has them on the road).
                    if (!isWantedType(head->vehicleType) || front == nullptr || !World::validCoords(front->position)
                        || front->position.z < World::TileManager::getHeight(front->position).landHeight
                        || componentCount(train.cars.firstCar) != parts)
                    {
                        continue;
                    }
                    const auto speed = train.veh2->currentSpeed.getRaw();
                    if (_followed == EntityId::null || speed > bestSpeed)
                    {
                        bestSpeed = speed;
                        _followed = head->id;
                    }
                }
                if (auto* head = EntityManager::get<Vehicles::VehicleHead>(_followed))
                {
                    Vehicles::Vehicle train(*head);
                    const bool ok = header && dressLeadCar(train, *header);
                    Logging::info("LIGHTSHOT: no {} in this save, lead car of train {} drawn as {}: {}", wantModel, enumValue(_followed), wantModel, ok ? "ok" : "failed");
                }
            }
            if (_followed == EntityId::null)
            {
                Logging::error("LIGHTSHOT: no moving train in this save");
                _lightshotDone = true;
                return;
            }
            // OPENLOCO_LIGHTSHOT_ZOOM=n: zoomed out (e.g. 1 for an overview of several loops).
            const char* zoomEnv = std::getenv("OPENLOCO_LIGHTSHOT_ZOOM");
            main->viewportZoomSet(zoomEnv != nullptr ? static_cast<int8_t>(std::atoi(zoomEnv) & 3) : 0, false);
            // v4.13 beta 3: OPENLOCO_LIGHTSHOT_ROTATE=n turns the view n times to the right, so
            // the same vehicle can be seen from the back (tail lights) as well as from the front.
            if (const char* rotEnv = std::getenv("OPENLOCO_LIGHTSHOT_ROTATE"); rotEnv != nullptr && _lightshotWritten == 0)
            {
                for (int i = std::atoi(rotEnv) & 3; i > 0; i--)
                {
                    main->viewportRotateRight();
                }
            }
            Logging::info("LIGHTSHOT: following train {}", enumValue(_followed));
            logPartLoads();
            // v5.0 HD work: OPENLOCO_LIGHTSHOT_COLOUR=<Colour index> repaints the followed vehicle
            // (e.g. 27 red, 1 grey for silver), so a new sprite's company-colour shading can be
            // checked in more than the owner's colour. Lightshot runs are never saved.
            if (const char* colourEnv = std::getenv("OPENLOCO_LIGHTSHOT_COLOUR"); colourEnv != nullptr)
            {
                const auto colour = static_cast<Colour>(std::clamp(std::atoi(colourEnv), 0, static_cast<int>(Colour::max) - 1));
                if (auto* followedHead = EntityManager::get<Vehicles::VehicleHead>(_followed))
                {
                    Vehicles::Vehicle repainted(*followedHead);
                    for (auto& car : repainted.cars)
                    {
                        for (auto& part : car)
                        {
                            if (part.body != nullptr)
                            {
                                part.body->colourScheme.primary = colour;
                            }
                            for (auto* bogie : { part.front, part.back })
                            {
                                if (bogie != nullptr)
                                {
                                    bogie->colourScheme.primary = colour;
                                }
                            }
                        }
                    }
                    Logging::info("LIGHTSHOT: train {} repainted in colour {}", enumValue(_followed), enumValue(colour));
                }
            }
            // OPENLOCO_LIGHTSHOT_VEHLIST=1 (14.12.2026): also open the owner's vehicle list of this
            // type, so the list row drawing (drawTrainInline) shows up in the shots.
            if (const char* listEnv = std::getenv("OPENLOCO_LIGHTSHOT_VEHLIST"); listEnv != nullptr && *listEnv == '1')
            {
                if (auto* listHead = EntityManager::get<Vehicles::VehicleHead>(_followed))
                {
                    Ui::Windows::VehicleList::open(listHead->owner, listHead->vehicleType);
                    Logging::info("LIGHTSHOT: vehicle list opened");
                }
            }
        }
        auto* head = EntityManager::get<Vehicles::VehicleHead>(_followed);
        if (head == nullptr)
        {
            _lightshotDone = true;
            return;
        }
        Vehicles::Vehicle train(*head);
        // v4.13 beta 2: the chosen train may drive into a tunnel later - then pick another one,
        // the shots of the hill above show no vehicle lights.
        const auto& frontPos = train.cars.firstCar.front->position;
        const char* pinnedEnv = std::getenv("OPENLOCO_LIGHTSHOT_TRAIN");
        if (pinnedEnv == nullptr && World::validCoords(frontPos) && frontPos.z < World::TileManager::getHeight(frontPos).landHeight)
        {
            Logging::info("LIGHTSHOT: train {} went underground, picking another", enumValue(_followed));
            _followed = EntityId::null;
            return;
        }
        // v4.13 beta 4: OPENLOCO_LIGHTSHOT_TOUR=1 - wait until the lead car stands in the open
        // (no station, no bridge under either end), pause, and shoot it from all four sides.
        // OPENLOCO_LIGHTSHOT_TOUR=2: the same wait for the open, then a clip - the game keeps
        // running and every second frame is saved (for GIFs).
        const char* tourEnv = std::getenv("OPENLOCO_LIGHTSHOT_TOUR");
        if (tourEnv != nullptr && *tourEnv == '2')
        {
            const auto& car = train.cars.firstCar;
            if (!_clipStarted)
            {
                main->viewportCentreOnTile(frontPos);
                main->invalidate();
                const auto clear = [](const Vehicles::VehicleBogie* bogie) {
                    if (bogie == nullptr || !World::validCoords(bogie->position))
                    {
                        return false;
                    }
                    for (auto& el : World::TileManager::get(bogie->position))
                    {
                        if (auto* track = el.as<World::TrackElement>(); track != nullptr && (track->hasStationElement() || track->hasBridge()))
                        {
                            return false;
                        }
                        if (el.as<World::StationElement>() != nullptr || el.as<World::BuildingElement>() != nullptr)
                        {
                            return false;
                        }
                    }
                    return true;
                };
                const bool pinned = std::getenv("OPENLOCO_LIGHTSHOT_TRAIN") != nullptr || townView();
                if (++_tourFollow < 60 || (!pinned && (!clear(car.front) || !clear(car.back))))
                {
                    return;
                }
                _clipStarted = true;
                Logging::info("LIGHTSHOT: train {} in the open, clip starts", enumValue(_followed));
            }
            // OPENLOCO_LIGHTSHOT_STATIC=1: the camera stays where the clip started (an overview
            // of the test track with everything moving), instead of following the vehicle.
            const char* staticEnv = std::getenv("OPENLOCO_LIGHTSHOT_STATIC");
            const bool isStatic = staticEnv != nullptr && *staticEnv == '1';
            // Scrolling takes a few frames: a static camera is aimed during the first 20 and
            // only then do the shots begin.
            // The point is still set every frame: with the window off screen the game would
            // otherwise edge-scroll the view away.
            if (!isStatic || _tourFrames < 20)
            {
                _staticCentre = car.body != nullptr ? car.body->position : frontPos;
            }
            if (const auto town = townView(); town && (_tourFrames < 40 || std::getenv("OPENLOCO_LIGHTSHOT_STOPS") == nullptr))
            {
                _staticCentre = *town;
            }
            if (_jumpedView.has_value())
            {
                main->viewportConfigurations[0].savedViewX = _jumpedView->first;
                main->viewportConfigurations[0].savedViewY = _jumpedView->second;
            }
            else
            {
                main->viewportCentreOnTile(_staticCentre);
            }
            // OPENLOCO_LIGHTSHOT_STOPS=<row>[b] (28.12.2026): opens the list of stops of the town in
            // the middle, points at that row and clicks it (the log says where the view went); with
            // a b the button for building and removing is pressed as well.
            if (const char* stops = std::getenv("OPENLOCO_LIGHTSHOT_STOPS"); stops != nullptr && *stops != 0 && _tourFrames == 40)
            {
                auto town = TownManager::getClosestTownAndDensity(World::Pos2(_staticCentre));
                if (const std::string_view what(stops); town && (what.ends_with("m") || what.ends_with("M")))
                {
                    // marking needs own stops on roads: the town that has the most of them
                    std::map<TownId, size_t> own;
                    for (const auto& station : StationManager::stations())
                    {
                        if (station.owner == CompanyManager::getControllingId() && (station.flags & StationFlags::transportModeRoad) != StationFlags::none
                            && (station.flags & StationFlags::flag_5) == StationFlags::none)
                        {
                            own[station.town]++;
                        }
                    }
                    const auto best = std::max_element(own.begin(), own.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
                    Logging::info("LIGHTSHOT: {} towns with own road stops, most: {}", own.size(), best == own.end() ? 0 : best->second);
                    if (best != own.end())
                    {
                        town->first = best->first;
                    }
                }
                if (town)
                {
                    auto* list = Ui::Windows::Town::openStations(enumValue(town->first));
                    const auto y = static_cast<int16_t>(std::atoi(stops) * 10 + 5);
                    list->callScrollMouseOver(20, y, 0);
                    list->callScrollMouseDown(20, y, 0);
                    if (const auto* station = StationManager::get(StationId(list->rowHover)); list->rowHover != -1 && station != nullptr)
                    {
                        const World::Pos3 at(station->x, station->y, station->z);
                        const auto want = World::gameToScreen(at, Ui::WindowManager::getCurrentRotation());
                        const auto& view = main->viewportConfigurations[0];
                        Logging::info("LIGHTSHOT: {} stops listed, row {} is station {} at {} {}, view goes to {} {}", list->rowCount, std::atoi(stops), list->rowHover, want.x, want.y, view.savedViewX + main->viewports[0]->viewWidth / 2, view.savedViewY + main->viewports[0]->viewHeight / 2);
                        _staticCentre = at;
                    }
                    if (std::string_view(stops).ends_with("b"))
                    {
                        list->callOnMouseUp(13, Ui::WidgetId::none);
                    }
                    // m marks the first own stops, M also pulls them down.
                    if (const std::string_view what(stops); what.ends_with("m") || what.ends_with("M"))
                    {
                        std::set<StationId> marked;
                        for (int16_t row = 0; row < list->rowCount && marked.size() < 4; row++)
                        {
                            const auto id = StationId(list->rowInfo[row]);
                            if (StationManager::get(id)->owner == CompanyManager::getControllingId())
                            {
                                list->callScrollMouseDown(5, row * 10 + 5, 0);
                                marked.insert(id);
                            }
                        }
                        Logging::info("LIGHTSHOT: {} stops marked", marked.size());
                        if (what.ends_with("M"))
                        {
                            // The question runs its own loop: the list takes the picture of it and says yes.
                            static int questionTicks;
                            static const Ui::WindowEventList* usual;
                            static Ui::WindowEventList answering;
                            questionTicks = 0;
                            usual = list->eventHandlers;
                            answering = *usual;
                            answering.onUpdate = [](Ui::Window& self) {
                                usual->onUpdate(self);
                                auto* question = Ui::WindowManager::find(Ui::WindowType::confirmationPrompt);
                                if (question == nullptr || ++questionTicks < 8)
                                {
                                    return;
                                }
                                Ui::saveScreenshotTo((Environment::getPathNoWarning(Environment::PathId::screenshots).parent_path() / "question.png").u8string());
                                question->callOnMouseUp(3, Ui::WidgetId::none);
                            };
                            list->eventHandlers = &answering;
                            list->callOnMouseUp(14, Ui::WidgetId::none);
                            list = Ui::WindowManager::find(Ui::WindowType::town, enumValue(town->first));
                            list->eventHandlers = usual;
                            const auto left = std::count_if(marked.begin(), marked.end(), [](StationId id) { return (StationManager::get(id)->flags & StationFlags::transportModeRoad) != StationFlags::none; });
                            Logging::info("LIGHTSHOT: question shown for {} ticks, {} of the marked stops still stand", questionTicks, left);
                        }
                    }
                    // c closes the list again, so do v and V below.
                    if (const std::string_view what(stops); what.ends_with("c") || what.ends_with("v") || what.ends_with("V"))
                    {
                        Ui::WindowManager::close(list);
                    }
                }
            }
            // OPENLOCO_LIGHTSHOT_WINDOW=routes, lines, options:<tab>[,<widget>], search:<text> or jump:<text> (goes to
            // the first one found; 28.12.2026): that window in the picture.
            if (const char* wanted = std::getenv("OPENLOCO_LIGHTSHOT_WINDOW"); wanted != nullptr && _tourFrames == 40)
            {
                const std::string_view what(wanted);
                Logging::info("LIGHTSHOT: opening '{}'", what);
                if (what.starts_with("search:") || what.starts_with("jump:"))
                {
                    if (auto* window = Ui::Windows::Search::openWith(std::string(what.substr(what.find(':') + 1)), what.starts_with("jump:")); window != nullptr)
                    {
                        Logging::info("LIGHTSHOT: {} names found", window->rowCount);
                        if (what.starts_with("jump:"))
                        {
                            _jumpedView = { main->viewportConfigurations[0].savedViewX, main->viewportConfigurations[0].savedViewY };
                        }
                    }
                }
                else if (what == "cinema")
                {
                    Ui::Cinema::start();
                }
                else if (what.starts_with("options:"))
                {
                    // options:<tab>[,<widget>...]: that tab of the options, then a click on each widget.
                    // <widget>=<n> picks entry n of a list, <widget>= only opens the list.
                    auto* window = Ui::Windows::Options::open();
                    int click = 4; // the first tab
                    std::stringstream clicks{ std::string(what.substr(what.find(':') + 1)) };
                    for (std::string item; window != nullptr && std::getline(clicks, item, ','); click = 0)
                    {
                        const auto widget = static_cast<Ui::WidgetIndex_t>(click + std::atoi(item.c_str()));
                        if (const auto list = item.find('='); list == std::string::npos)
                        {
                            window->callOnMouseUp(widget, Ui::WidgetId::none);
                        }
                        else if (list + 1 < item.size())
                        {
                            window->callOnDropdown(widget, Ui::WidgetId::none, static_cast<int16_t>(std::atoi(item.c_str() + list + 1)));
                        }
                        else
                        {
                            window->callOnMouseDown(widget, Ui::WidgetId::none);
                        }
                    }
                }
                else if (what == "routes" || what == "lines")
                {
                    Ui::Windows::RouteManager::showLines(what == "lines");
                    Ui::Windows::RouteManager::open();
                }
            }
            // OPENLOCO_LIGHTSHOT_WINDOW=cinema: 30 pictures of one vehicle, 30 of another, then the usual view.
            if (Ui::Cinema::isActive() && (_tourFrames == 100 || _tourFrames == 160))
            {
                Ui::Cinema::handleKey(_tourFrames == 100 ? SDLK_SPACE : SDLK_ESCAPE);
            }
            // With the menu that also opens the search.
            if (auto* toolbar = Ui::WindowManager::find(Ui::WindowType::topToolbar); toolbar != nullptr && _jumpedView.has_value() && _tourFrames == 80)
            {
                toolbar->callOnMouseDown(Ui::Windows::ToolbarTop::Common::Widx::towns_menu, Ui::WidgetId::none);
            }
            // v opens the view menu just before the picture, V picks "all stops when zoomed out" in it first.
            if (const char* stops = std::getenv("OPENLOCO_LIGHTSHOT_STOPS"); stops != nullptr && _tourFrames == 80)
            {
                const std::string_view what(stops);
                auto* toolbar = Ui::WindowManager::find(Ui::WindowType::topToolbar);
                if (toolbar != nullptr && (what.ends_with("v") || what.ends_with("V")))
                {
                    if (what.ends_with("V"))
                    {
                        toolbar->callOnDropdown(Ui::Windows::ToolbarTop::Common::Widx::view_menu, Ui::WidgetId::none, 14);
                    }
                    toolbar->callOnMouseDown(Ui::Windows::ToolbarTop::Common::Widx::view_menu, Ui::WidgetId::none);
                }
            }
            if (car.body != nullptr)
            {
                stageLoad(*car.body, _lightshotWritten);
            }
            // OPENLOCO_LIGHTSHOT_STEAM=<n> (28.12.2026): the followed engine puffs smoke object n,
            // even when it only rolls.
            if (const char* steam = std::getenv("OPENLOCO_LIGHTSHOT_STEAM"); steam != nullptr && _tourFrames % 3 == 0)
            {
                Exhaust::create(frontPos + World::Pos3(0, 0, 30), static_cast<uint8_t>(std::atoi(steam)));
            }
            Gfx::invalidateScreen();
            if (++_tourFrames % 2 != 0 || (isStatic && _tourFrames <= (townView() ? 80 : 20)))
            {
                return;
            }
            const auto folder = Environment::getPathNoWarning(Environment::PathId::screenshots).parent_path() / "lightshot";
            Environment::autoCreateDirectory(folder);
            Ui::saveScreenshotTo((folder / fmt::format("frame_{:03}.png", _lightshotWritten)).u8string());
            if (car.body != nullptr)
            {
                noteLoad(*car.body, folder, _lightshotWritten);
            }
            if (++_lightshotWritten >= total)
            {
                Logging::info("LIGHTSHOT: done, {} frames in {}", _lightshotWritten, folder.u8string());
                _lightshotDone = true;
            }
            return;
        }
        if (tourEnv != nullptr && *tourEnv == '1')
        {
            const auto& car = train.cars.firstCar;
            const auto inTheOpen = [](const Vehicles::VehicleBogie* bogie) {
                if (bogie == nullptr || !World::validCoords(bogie->position))
                {
                    return false;
                }
                for (auto& el : World::TileManager::get(bogie->position))
                {
                    if (auto* track = el.as<World::TrackElement>(); track != nullptr && (track->hasStationElement() || track->hasBridge()))
                    {
                        return false;
                    }
                    if (el.as<World::StationElement>() != nullptr || el.as<World::BuildingElement>() != nullptr)
                    {
                        return false;
                    }
                }
                return true;
            };
            if (!SceneManager::isPaused())
            {
                main->viewportCentreOnTile(frontPos);
                main->invalidate();
                // Zoom and scrolling take effect over the next frames, which a paused game does
                // not run: follow for a moment first.
                if (++_tourFollow < 60 || !inTheOpen(car.front) || !inTheOpen(car.back))
                {
                    return;
                }
                SceneManager::setPauseFlag(PauseFlags::player);
                _tourFrames = 0;
                Logging::info("LIGHTSHOT: train {} paused in the open for the tour", enumValue(_followed));
            }
            const auto& mid = car.body != nullptr ? car.body->position : frontPos;
            main->viewportCentreOnTile(mid);
            // The whole screen: while paused only dirty parts are redrawn, and a window that was
            // resized after the start kept black margins in the shots.
            Gfx::invalidateScreen();
            if (++_tourFrames % 8 != 0)
            {
                return;
            }
            const auto folder = Environment::getPathNoWarning(Environment::PathId::screenshots).parent_path() / "lightshot";
            Environment::autoCreateDirectory(folder);
            Ui::saveScreenshotTo((folder / fmt::format("frame_{:03}.png", _lightshotWritten)).u8string());
            _lightshotWritten++;
            main->viewportRotateRight();
            if (_lightshotWritten >= 4 || _lightshotWritten >= total)
            {
                Logging::info("LIGHTSHOT: done, {} frames in {}", _lightshotWritten, folder.u8string());
                _lightshotDone = true;
            }
            return;
        }
        main->viewportCentreOnTile(frontPos);
        main->invalidate();
        if (_lightshotFrames % 4 != 0)
        {
            return;
        }
        const auto folder = Environment::getPathNoWarning(Environment::PathId::screenshots).parent_path() / "lightshot";
        Environment::autoCreateDirectory(folder);
        Ui::saveScreenshotTo((folder / fmt::format("frame_{:03}.png", _lightshotWritten)).u8string());
        if (++_lightshotWritten >= total)
        {
            Logging::info("LIGHTSHOT: done, {} frames in {}", _lightshotWritten, folder.u8string());
            _lightshotDone = true;
        }
    }

    static int _lampFrames = 0;
    static bool _lampsDone = false;

    void update()
    {
        // v4.13 beta 4: measure the lamps of every vehicle model / draw the check sheets. Runs
        // in the title screen as well; the models are loaded one at a time like in the object
        // selection.
        if (const auto& options = getCommandLineOptions(); !_lampsDone && (options.lampCalibrate || options.lampCheck))
        {
            if (Ui::WindowManager::getMainWindow() != nullptr && ++_lampFrames >= kSettleFrames)
            {
                _lampsDone = true;
                if (options.lampCalibrate)
                {
                    VehicleLamps::runCalibration();
                }
                else
                {
                    VehicleLamps::runCheckSheets();
                }
            }
        }
        LampTrack::update();
        if (const auto& lightshot = getCommandLineOptions().lightshot)
        {
            updateLightshot(*lightshot);
        }
        if (_done)
        {
            return;
        }
        const auto& options = getCommandLineOptions();
        if (!options.showcase)
        {
            _done = true;
            return;
        }
        if (SceneManager::isTitleMode() || SceneManager::isNetworked())
        {
            return;
        }
        auto* main = Ui::WindowManager::getMainWindow();
        if (main == nullptr || main->viewports[0] == nullptr)
        {
            return;
        }
        if (++_frames < kSettleFrames)
        {
            return;
        }
        _done = true;
        run(trimmed(*options.showcase));
    }
}
