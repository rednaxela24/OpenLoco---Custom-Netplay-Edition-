#include "LampTrack.h"
#include "CommandLine.h"
#include "Config.h"
#include "Environment.h"
#include "GameCommands/GameCommands.h"
#include "GameCommands/Road/CreateRoad.h"
#include "GameCommands/Terraform/ClearLand.h"
#include "GameCommands/Track/CreateTrack.h"
#include "GameCommands/Vehicles/CreateVehicle.h"
#include "GameCommands/Vehicles/VehicleChangeRunningMode.h"
#include "GameCommands/Vehicles/VehiclePlace.h"
#include "Localisation/StringManager.h"
#include "Logging.h"
#include "Map/SurfaceElement.h"
#include "Map/TileManager.h"
#include "Map/Track/SubpositionData.h"
#include "Map/Track/TrackData.h"
#include "Map/Track/TrackEnum.h"
#include "Map/TreeElement.h"
#include "Objects/ObjectIndex.h"
#include "Objects/ObjectManager.h"
#include "Objects/RoadObject.h"
#include "Objects/TrackObject.h"
#include "Objects/VehicleObject.h"
#include "S5/S5.h"
#include "SceneManager.h"
#include "Ui/WindowManager.h"
#include "World/CompanyManager.h"
#include <OpenLoco/Engine/World.hpp>
#include <algorithm>
#include <cstdlib>
#include <fmt/format.h>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace OpenLoco::LampTrack
{
    using namespace OpenLoco::World;
    using namespace OpenLoco::World::Track;
    using namespace OpenLoco::Diagnostics;

    static int _frames = 0;
    static bool _done = false;
    constexpr int kSettleFrames = 60;

    static std::string nameOf(const ObjectHeader& header)
    {
        auto n = header.getName();
        while (!n.empty() && (n.back() == ' ' || n.back() == 0))
        {
            n.remove_suffix(1);
        }
        return std::string(n);
    }

    struct Candidate
    {
        ObjectHeader header;
        std::string name;
        TransportMode mode;
        std::vector<ObjectHeader> required;
    };

    // Every model with an engine of its own: those lead a train or drive alone.
    static std::vector<Candidate> findCandidates()
    {
        // OPENLOCO_LAMPTRACK_ONLY=<name>[,<name>...]: only these models. A small comparison map
        // (HD model next to a renamed copy of its original object, which has no HD pictures)
        // does not run into the object image limit that a map with every model hits.
        std::set<std::string> only;
        if (const char* env = std::getenv("OPENLOCO_LAMPTRACK_ONLY"); env != nullptr)
        {
            std::string_view rest(env);
            while (!rest.empty())
            {
                const auto comma = rest.find(',');
                if (auto part = rest.substr(0, comma); !part.empty())
                {
                    only.emplace(part);
                }
                rest = comma == std::string_view::npos ? std::string_view{} : rest.substr(comma + 1);
            }
        }
        std::vector<Candidate> out;
        for (const auto& pair : ObjectManager::getAvailableObjects(ObjectType::vehicle))
        {
            const auto& header = pair.object._header;
            if (!only.empty() && !only.contains(nameOf(header)))
            {
                continue;
            }
            auto meta = ObjectManager::loadTemporaryObject(header);
            if (!meta)
            {
                continue;
            }
            const auto* obj = reinterpret_cast<const VehicleObject*>(ObjectManager::getTemporaryObject());
            if (obj != nullptr && (obj->mode == TransportMode::rail || obj->mode == TransportMode::road) && obj->power > 0)
            {
                out.push_back(Candidate{ header, nameOf(header), obj->mode, meta->dependentObjects.required });
            }
            ObjectManager::freeTemporaryObject();
        }
        std::sort(out.begin(), out.end(), [](const Candidate& a, const Candidate& b) {
            if (a.mode != b.mode)
            {
                return a.mode == TransportMode::rail;
            }
            return a.name < b.name;
        });
        return out;
    }

    // Loads what the models need (track, road, overhead wires) and the models themselves.
    static int loadObjects(const std::vector<Candidate>& candidates)
    {
        int loaded = 0;
        for (const auto& c : candidates)
        {
            for (const auto& dep : c.required)
            {
                if (!ObjectManager::findObjectHandle(dep) && ObjectManager::load(dep))
                {
                    loaded++;
                }
            }
        }
        for (const auto& c : candidates)
        {
            if (!ObjectManager::findObjectHandle(c.header) && ObjectManager::load(c.header))
            {
                loaded++;
            }
        }
        ObjectManager::reloadAll();
        return loaded;
    }

    // A closed loop: straight, 90 degree curve, four times. Returns the start of every piece
    // (rotation 0 at the origin), or nothing if the pieces do not close.
    template<typename GetCoords>
    static std::optional<std::vector<std::pair<Pos3, uint8_t>>> loopPieces(uint8_t straight, uint8_t curve, int straights, GetCoords&& coords)
    {
        std::vector<std::pair<Pos3, uint8_t>> out;
        Pos3 pos{ 0, 0, 0 };
        uint8_t rot = 0;
        for (int side = 0; side < 4; side++)
        {
            for (int i = 0; i < straights + 1; i++)
            {
                const uint8_t id = i < straights ? straight : curve;
                out.push_back({ pos, static_cast<uint8_t>((id << 3) | rot) });
                const auto& c = coords(static_cast<uint16_t>((id << 3) | rot));
                pos += c.pos;
                if (c.rotationEnd > 3)
                {
                    return std::nullopt;
                }
                rot = c.rotationEnd & 3;
            }
        }
        if (pos != Pos3{ 0, 0, 0 } || rot != 0)
        {
            return std::nullopt;
        }
        return out;
    }

    struct Layout
    {
        std::vector<std::pair<Pos3, uint8_t>> pieces;
        int sizeTiles; // square footprint, in tiles
    };

    static int footprint(const std::vector<std::pair<Pos3, uint8_t>>& pieces)
    {
        int minX = 0, maxX = 0, minY = 0, maxY = 0;
        for (const auto& [p, tad] : pieces)
        {
            minX = std::min<int>(minX, p.x);
            maxX = std::max<int>(maxX, p.x);
            minY = std::min<int>(minY, p.y);
            maxY = std::max<int>(maxY, p.y);
        }
        return std::max(maxX - minX, maxY - minY) / kTileSize + 2;
    }

    static uint8_t trackMods(const VehicleObject& veh, uint8_t trackObjectId)
    {
        const auto* track = ObjectManager::get<TrackObject>(trackObjectId);
        if (track == nullptr)
        {
            return 0;
        }
        uint8_t mods = 0;
        for (uint8_t i = 0; i < track->numMods && i < 4; i++)
        {
            for (uint8_t j = 0; j < veh.numTrackExtras && j < 4; j++)
            {
                if (track->mods[i] == veh.requiredTrackExtras[j])
                {
                    mods |= 1 << i;
                }
            }
            if (veh.hasFlags(VehicleObjectFlags::rackRail) && track->mods[i] == veh.rackRailType)
            {
                mods |= 1 << i;
            }
        }
        return mods;
    }

    static uint8_t roadMods(const VehicleObject& veh, uint8_t roadObjectId)
    {
        const auto* road = ObjectManager::get<RoadObject>(roadObjectId);
        if (road == nullptr)
        {
            return 0;
        }
        uint8_t mods = 0;
        for (uint8_t i = 0; i < road->numMods && i < 2; i++)
        {
            for (uint8_t j = 0; j < veh.numTrackExtras && j < 4; j++)
            {
                if (road->mods[i] == veh.requiredTrackExtras[j])
                {
                    mods |= 1 << i;
                }
            }
        }
        return mods;
    }

    // For vehicles that run on any road: the road most other road vehicles use (the first
    // road object can be one the player cannot build on open land).
    static std::optional<uint8_t> anyRoad(const std::vector<Candidate>& candidates)
    {
        std::map<uint8_t, int> uses;
        for (const auto& c : candidates)
        {
            const auto handle = ObjectManager::findObjectHandle(c.header);
            const auto* veh = handle ? ObjectManager::get<VehicleObject>(handle->id) : nullptr;
            if (veh == nullptr || veh->mode != TransportMode::road || veh->trackType == 0xFF)
            {
                continue;
            }
            const auto* road = ObjectManager::get<RoadObject>(veh->trackType);
            if (road != nullptr && road->hasFlags(RoadObjectFlags::isRoad))
            {
                uses[veh->trackType]++;
            }
        }
        std::optional<uint8_t> best;
        int most = 0;
        for (const auto& [id, n] : uses)
        {
            if (n > most)
            {
                most = n;
                best = id;
            }
        }
        if (best)
        {
            return best;
        }
        for (uint8_t i = 0; i < ObjectManager::getMaxObjects(ObjectType::road); i++)
        {
            const auto* road = ObjectManager::get<RoadObject>(i);
            if (road != nullptr && road->hasFlags(RoadObjectFlags::isRoad))
            {
                return i;
            }
        }
        return std::nullopt;
    }

    // Levels a square of open land (nothing but ground and trees on it) to its middle height,
    // so a loop can be laid on it. Towns, track, industry and water stay as they are, and so
    // does land with more than four height steps in it (that would leave a deep pit whose walls
    // hide the vehicles) - then the square is left alone and false returned.
    static bool flatten(const TilePos2& origin, int sizeTiles)
    {
        std::vector<uint8_t> heights;
        for (int y = 0; y < sizeTiles; y++)
        {
            for (int x = 0; x < sizeTiles; x++)
            {
                const TilePos2 t(origin.x + x, origin.y + y);
                if (!validCoords(t))
                {
                    return false;
                }
                for (auto& el : TileManager::get(t))
                {
                    if (auto* surface = el.as<SurfaceElement>(); surface != nullptr)
                    {
                        if (surface->water() != 0 || surface->isIndustrial())
                        {
                            return false;
                        }
                        heights.push_back(surface->baseZ());
                        continue;
                    }
                    if (el.as<TreeElement>() == nullptr)
                    {
                        return false;
                    }
                }
            }
        }
        if (heights.empty())
        {
            return false;
        }
        std::sort(heights.begin(), heights.end());
        // One height step is 4 in baseZ; with the middle height no wall is higher than two.
        if (heights.back() - heights.front() > 16)
        {
            return false;
        }
        const uint8_t z = heights[heights.size() / 2];
        GameCommands::ClearLandArgs clear{};
        clear.pointA = toWorldSpace(origin);
        clear.pointB = toWorldSpace(TilePos2(origin.x + sizeTiles - 1, origin.y + sizeTiles - 1));
        clear.centre = toWorldSpace(origin);
        GameCommands::doCommand(clear, GameCommands::Flags::apply | GameCommands::Flags::noErrorWindow);
        for (int y = 0; y < sizeTiles; y++)
        {
            for (int x = 0; x < sizeTiles; x++)
            {
                auto* surface = TileManager::get(TilePos2(origin.x + x, origin.y + y)).surface();
                if (surface != nullptr)
                {
                    surface->setBaseZ(z);
                    surface->setClearZ(z);
                    surface->setSlope(0);
                }
            }
        }
        return true;
    }

    // Builds (or with apply = false only tests) one loop with its origin at the given tile.
    static bool buildLoop(const Layout& layout, const Pos3& origin, bool rail, uint8_t objectId, uint8_t mods, bool apply)
    {
        const uint8_t flags = GameCommands::Flags::noErrorWindow | (apply ? GameCommands::Flags::apply : 0);
        for (const auto& [offset, tad] : layout.pieces)
        {
            const Pos3 pos = origin + offset;
            uint32_t res;
            if (rail)
            {
                GameCommands::TrackPlacementArgs args{};
                args.pos = pos;
                args.rotation = tad & 3;
                args.trackId = tad >> 3;
                args.mods = mods;
                args.bridge = 0xFF;
                args.trackObjectId = objectId;
                args.unk = false;
                args.unkFlags = 0;
                res = GameCommands::doCommand(args, flags);
            }
            else
            {
                GameCommands::RoadPlacementArgs args{};
                args.pos = pos;
                args.rotation = tad & 3;
                args.roadId = tad >> 3;
                args.mods = mods;
                args.bridge = 0xFF;
                args.roadObjectId = objectId;
                args.unkFlags = 0;
                res = GameCommands::doCommand(args, flags);
            }
            if (res == GameCommands::kFailure)
            {
                return false;
            }
        }
        return true;
    }

    // Grid cells around the middle of the map, nearest first.
    struct Grid
    {
        int cell;
        TilePos2 centre;
        std::set<std::pair<int, int>> used;
        std::map<std::tuple<bool, uint8_t, uint8_t>, std::set<std::pair<int, int>>> failed;
        std::vector<std::pair<int, int>> order;

        explicit Grid(int cellTiles)
            : cell(cellTiles)
            , centre(kMapColumns / 2, kMapRows / 2)
        {
            const int reach = (kMapColumns / 2 - 4) / cell;
            for (int y = -reach; y <= reach; y++)
            {
                for (int x = -reach; x <= reach; x++)
                {
                    order.push_back({ x, y });
                }
            }
            std::stable_sort(order.begin(), order.end(), [](auto a, auto b) {
                return std::max(std::abs(a.first), std::abs(a.second)) < std::max(std::abs(b.first), std::abs(b.second));
            });
        }

        TilePos2 tileOf(std::pair<int, int> c) const
        {
            return TilePos2(centre.x + c.first * cell, centre.y + c.second * cell);
        }
    };

    static void run()
    {
        auto& config = Config::get();
        const bool lockedBefore = config.buildLockedVehicles;
        config.buildLockedVehicles = true;
        if (auto* company = CompanyManager::getPlayerCompany())
        {
            company->cash = currency48_t(static_cast<int64_t>(2'000'000'000));
        }

        const auto candidates = findCandidates();
        const int newlyLoaded = loadObjects(candidates);
        Logging::info("LAMPTRACK: {} models with an engine, {} objects loaded", candidates.size(), newlyLoaded);

        const auto railLoop = loopPieces(static_cast<uint8_t>(TrackId::straight), static_cast<uint8_t>(TrackId::rightCurveSmall), 2, [](uint16_t tad) -> const TrackData::TrackCoordinates& { return TrackData::getUnkTrack(tad); });
        const auto roadLoop = loopPieces(static_cast<uint8_t>(RoadId::straight), static_cast<uint8_t>(RoadId::rightCurveSmall), 2, [](uint16_t tad) -> const TrackData::TrackCoordinates& { return TrackData::getUnkRoad(tad); });
        const auto railLoopLong = loopPieces(static_cast<uint8_t>(TrackId::straight), static_cast<uint8_t>(TrackId::rightCurveSmall), 6, [](uint16_t tad) -> const TrackData::TrackCoordinates& { return TrackData::getUnkTrack(tad); });
        const auto roadLoopLong = loopPieces(static_cast<uint8_t>(RoadId::straight), static_cast<uint8_t>(RoadId::rightCurveSmall), 6, [](uint16_t tad) -> const TrackData::TrackCoordinates& { return TrackData::getUnkRoad(tad); });
        const auto railLoopHuge = loopPieces(static_cast<uint8_t>(TrackId::straight), static_cast<uint8_t>(TrackId::rightCurveSmall), 10, [](uint16_t tad) -> const TrackData::TrackCoordinates& { return TrackData::getUnkTrack(tad); });
        const auto roadLoopHuge = loopPieces(static_cast<uint8_t>(RoadId::straight), static_cast<uint8_t>(RoadId::rightCurveSmall), 10, [](uint16_t tad) -> const TrackData::TrackCoordinates& { return TrackData::getUnkRoad(tad); });
        if (!railLoop || !roadLoop || !railLoopLong || !roadLoopLong || !railLoopHuge || !roadLoopHuge)
        {
            Logging::error("LAMPTRACK: the loop pieces do not close (rail {}, road {})", railLoop.has_value(), roadLoop.has_value());
            config.buildLockedVehicles = lockedBefore;
            return;
        }
        const Layout rail{ *railLoop, footprint(*railLoop) };
        const Layout road{ *roadLoop, footprint(*roadLoop) };
        const Layout railLong{ *railLoopLong, footprint(*railLoopLong) };
        const Layout roadLong{ *roadLoopLong, footprint(*roadLoopLong) };
        Grid gridShort(std::max(rail.sizeTiles, road.sizeTiles) + 1);
        Grid gridLong(std::max(railLong.sizeTiles, roadLong.sizeTiles) + 1);
        const Layout railHuge{ *railLoopHuge, footprint(*railLoopHuge) };
        const Layout roadHuge{ *roadLoopHuge, footprint(*roadLoopHuge) };
        Grid gridHuge(std::max(railHuge.sizeTiles, roadHuge.sizeTiles) + 1);
        Logging::info("LAMPTRACK: loop {}x{} tiles (rail), {}x{} (road), grid {}", rail.sizeTiles, rail.sizeTiles, road.sizeTiles, road.sizeTiles, gridShort.cell);

        int built = 0;
        std::string failed;
        std::optional<Pos3> firstLoop;
        for (const auto& c : candidates)
        {
            const auto handle = ObjectManager::findObjectHandle(c.header);
            const auto* veh = handle ? ObjectManager::get<VehicleObject>(handle->id) : nullptr;
            if (veh == nullptr)
            {
                failed += c.name + "(not loaded) ";
                continue;
            }
            const bool isRail = veh->mode == TransportMode::rail;
            std::optional<uint8_t> objectId;
            if (veh->trackType != 0xFF)
            {
                objectId = veh->trackType;
            }
            else if (!isRail)
            {
                objectId = anyRoad(candidates);
            }
            if (!objectId)
            {
                failed += c.name + "(no track) ";
                continue;
            }
            const uint8_t mods = isRail ? trackMods(*veh, *objectId) : roadMods(*veh, *objectId);
            const auto* layoutPtr = isRail ? &rail : &road;
            bool placed = false;
            std::string placeError;
            std::optional<Pos3> origin;
            EntityId head = EntityId::null;
            for (int attempt = 0; attempt < 3 && !placed; attempt++)
            {
                if (attempt == 1)
                {
                    // Too long for the small loop: a bigger one.
                    layoutPtr = isRail ? &railLong : &roadLong;
                }
                else if (attempt == 2)
                {
                    layoutPtr = isRail ? &railHuge : &roadHuge;
                }
                const auto& layout = *layoutPtr;
                auto& grid = attempt == 0 ? gridShort : (attempt == 1 ? gridLong : gridHuge);

                // The nearest free cell where the whole loop can be built on the ground as it is.
                // Cells that failed are remembered per kind of track - a cell too steep for one is
                // too steep for all of that kind, but not necessarily for a road.
                auto& unusable = grid.failed[{ isRail, *objectId, static_cast<uint8_t>(mods | (attempt << 7)) }];
                origin.reset();
                std::string firstError;
                for (const auto& cell : grid.order)
                {
                    if (grid.used.contains(cell) || unusable.contains(cell))
                    {
                        continue;
                    }
                    const auto tile = grid.tileOf(cell);
                    if (!validCoords(toWorldSpace(tile)))
                    {
                        continue;
                    }
                    const auto* surface = TileManager::get(tile).surface();
                    if (surface == nullptr || surface->water() != 0)
                    {
                        continue;
                    }
                    Pos3 at(toWorldSpace(tile), surface->baseHeight());
                    bool fits = buildLoop(layout, at, isRail, *objectId, mods, false);
                    if (!fits && flatten(TilePos2(tile.x - 1, tile.y - 1), layout.sizeTiles + 1))
                    {
                        // The ground has a new height now.
                        at.z = TileManager::get(tile).surface()->baseHeight();
                        fits = buildLoop(layout, at, isRail, *objectId, mods, false);
                    }
                    if (fits)
                    {
                        grid.used.insert(cell);
                        origin = at;
                        break;
                    }
                    if (firstError.empty())
                    {
                        firstError = StringManager::getString(GameCommands::getErrorText());
                    }
                    unusable.insert(cell);
                }
                if (!origin || !buildLoop(layout, *origin, isRail, *objectId, mods, true))
                {
                    placeError = fmt::format("no room: {}, {} {} mods {}", firstError, isRail ? "track" : "road", *objectId, mods);
                    break;
                }

                if (head == EntityId::null)
                {
                    GameCommands::VehicleCreateArgs create{};
                    create.vehicleId = EntityId::null;
                    create.vehicleType = handle->id;
                    if (GameCommands::doCommand(create, GameCommands::Flags::apply | GameCommands::Flags::noErrorWindow) == GameCommands::kFailure)
                    {
                        placeError = "not bought";
                        break;
                    }
                    head = GameCommands::getLegacyReturnState().lastCreatedVehicleId;
                }

                // On the middle of a straight; a long vehicle may need another spot or the other
                // direction.
                for (size_t i = 0; i < layout.pieces.size() && !placed; i++)
                {
                    for (uint16_t flip : { uint16_t{ 0 }, uint16_t{ 1 << 2 } })
                    {
                        GameCommands::VehiclePlacementArgs place{};
                        place.pos = *origin + layout.pieces[i].first;
                        place.trackAndDirection = layout.pieces[i].second;
                        const auto moves = isRail ? TrackData::getTrackSubPositon(place.trackAndDirection) : TrackData::getRoadPlacementSubPositon(place.trackAndDirection);
                        place.trackProgress = static_cast<uint16_t>(moves.size() / 2);
                        place.head = head;
                        place.convertGhost = false;
                        if (flip != 0)
                        {
                            const auto& c2 = isRail ? TrackData::getUnkTrack(place.trackAndDirection) : TrackData::getUnkRoad(place.trackAndDirection);
                            place.pos += c2.pos;
                            if (c2.rotationEnd < 12)
                            {
                                place.pos -= Pos3{ kRotationOffset[c2.rotationEnd], 0 };
                            }
                            place.trackAndDirection ^= flip;
                        }
                        if (GameCommands::doCommand(place, GameCommands::Flags::apply | GameCommands::Flags::noErrorWindow) != GameCommands::kFailure)
                        {
                            placed = true;
                            break;
                        }
                        placeError = fmt::format("not placed: {}", StringManager::getString(GameCommands::getErrorText()));
                    }
                }
            }
            if (!placed)
            {
                failed += fmt::format("{}({}) ", c.name, placeError);
                continue;
            }
            GameCommands::VehicleChangeRunningModeArgs start{};
            start.head = head;
            start.mode = GameCommands::VehicleChangeRunningModeArgs::Mode::startVehicle;
            GameCommands::doCommand(start, GameCommands::Flags::apply | GameCommands::Flags::noErrorWindow);
            built++;
            Logging::info("LAMPTRACK: {} runs as train {} at tile {},{}", c.name, enumValue(head), origin->x / World::kTileSize, origin->y / World::kTileSize);
            if (!firstLoop)
            {
                firstLoop = *origin;
            }
        }
        config.buildLockedVehicles = lockedBefore;
        Logging::info("LAMPTRACK: {} of {} models running on their own loop", built, candidates.size());
        if (!failed.empty())
        {
            Logging::info("LAMPTRACK: not built: {}", failed);
        }

        if (firstLoop)
        {
            if (auto* main = Ui::WindowManager::getMainWindow())
            {
                main->viewportCentreOnTile(*firstLoop);
            }
        }
        // The save folder itself (PathId::save points at the folder used last, e.g. autosave).
        // OPENLOCO_LAMPTRACK_NAME: another file name, so a second test map (e.g. the HD test map
        // built from a scenario) does not overwrite the lamp test track.
        const char* nameEnv = std::getenv("OPENLOCO_LAMPTRACK_NAME");
        const std::string fileName = (nameEnv != nullptr && *nameEnv != '\0') ? std::string(nameEnv) + ".SV5" : std::string("Lichter-Teststrecke.SV5");
        const auto path = Environment::getPath(Environment::PathId::autosave).parent_path() / fileName;
        const bool saved = S5::exportGameStateToFile(path, S5::SaveFlags::noWindowClose);
        Logging::info("LAMPTRACK: {} {}", saved ? "saved as" : "could not save", path.u8string());
    }

    void update()
    {
        if (_done || !getCommandLineOptions().lampTrack || SceneManager::isTitleMode() || SceneManager::isNetworked())
        {
            return;
        }
        if (Ui::WindowManager::getMainWindow() == nullptr || ++_frames < kSettleFrames)
        {
            return;
        }
        _done = true;
        run();
    }
}
