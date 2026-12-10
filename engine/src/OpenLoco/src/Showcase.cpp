#include "Showcase.h"
#include "CommandLine.h"
#include "Entities/EntityManager.h"
#include "Environment.h"
#include "GameCommands/Buildings/CreateBuilding.h"
#include "GameCommands/GameCommands.h"
#include "Graphics/Gfx.h"
#include "Graphics/VehicleLamps.h"
#include "LampTrack.h"
#include "Logging.h"
#include "Map/BuildingElement.h"
#include "Map/StationElement.h"
#include "Map/TileManager.h"
#include "Map/TrackElement.h"
#include "Objects/BuildingObject.h"
#include "Objects/ObjectIndex.h"
#include "Objects/ObjectManager.h"
#include "Objects/VehicleObject.h"
#include "SceneManager.h"
#include "Ui/Screenshot.h"
#include "Ui/Window.h"
#include "Ui/WindowManager.h"
#include "Vehicles/Vehicle.h"
#include "Vehicles/Vehicle2.h"
#include "Vehicles/VehicleBody.h"
#include "Vehicles/VehicleBogie.h"
#include "Vehicles/VehicleHead.h"
#include "Vehicles/VehicleManager.h"
#include "Viewport.hpp"
#include <OpenLoco/Core/Numerics.hpp>
#include <fmt/format.h>
#include <optional>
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

    static std::optional<uint8_t> findLoaded(std::string_view name)
    {
        for (uint8_t i = 0; i < ObjectManager::getMaxObjects(ObjectType::building); i++)
        {
            if (ObjectManager::get<BuildingObject>(i) == nullptr)
            {
                continue;
            }
            if (trimmed(ObjectManager::getHeader(LoadedObjectHandle{ ObjectType::building, i }).getName()) == name)
            {
                return i;
            }
        }
        return std::nullopt;
    }

    // Same steps as the in-game object selection (and ModSupport::addInstalledVehicleMods):
    // start from what the scenario has, add the object, load.
    static std::optional<uint8_t> loadIntoScenario(std::string_view name)
    {
        if (auto id = findLoaded(name))
        {
            Logging::info("SHOWCASE: '{}' is already part of this scenario (building object {})", name, *id);
            return id;
        }
        std::optional<ObjectHeader> header;
        for (const auto& pair : ObjectManager::getAvailableObjects(ObjectType::building))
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
        auto id = findLoaded(name);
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
        if (_followed == EntityId::null)
        {
            int32_t bestSpeed = 0;
            // v4.13: OPENLOCO_LIGHTSHOT_TYPE=road follows the fastest bus/truck/tram instead.
            const char* typeEnv = std::getenv("OPENLOCO_LIGHTSHOT_TYPE");
            const bool followRoad = typeEnv != nullptr && std::string_view(typeEnv) == "road";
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
                const bool isRoad = head->vehicleType == VehicleType::bus || head->vehicleType == VehicleType::truck || head->vehicleType == VehicleType::tram;
                if ((followRoad ? !isRoad : head->vehicleType != VehicleType::train) || (forced >= 0 && enumValue(head->id) != forced))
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
                    if (head->vehicleType != VehicleType::train || front == nullptr || !World::validCoords(front->position)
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
                const bool pinned = std::getenv("OPENLOCO_LIGHTSHOT_TRAIN") != nullptr;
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
            main->viewportCentreOnTile(_staticCentre);
            Gfx::invalidateScreen();
            if (++_tourFrames % 2 != 0 || (isStatic && _tourFrames <= 20))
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
