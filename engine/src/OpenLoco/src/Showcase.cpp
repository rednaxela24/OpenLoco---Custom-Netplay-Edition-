#include "Showcase.h"
#include "CommandLine.h"
#include "GameCommands/Buildings/CreateBuilding.h"
#include "GameCommands/GameCommands.h"
#include "Logging.h"
#include "Map/TileManager.h"
#include "Objects/BuildingObject.h"
#include "Objects/ObjectIndex.h"
#include "Objects/ObjectManager.h"
#include "SceneManager.h"
#include "Ui/Screenshot.h"
#include "Ui/Window.h"
#include "Ui/WindowManager.h"
#include "Entities/EntityManager.h"
#include "Environment.h"
#include "Vehicles/Vehicle.h"
#include "Vehicles/Vehicle2.h"
#include "Vehicles/VehicleBogie.h"
#include "Vehicles/VehicleHead.h"
#include "Vehicles/VehicleManager.h"
#include "Viewport.hpp"
#include <fmt/format.h>
#include <OpenLoco/Core/Numerics.hpp>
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
        Logging::info("SHOWCASE: built {} of {} ({} variations x 4 rotations) at tile ({}, {}), colour mask {:#x}, colours by row:{}",
            placed, rows * cols, rows, origin->x, origin->y, obj->colours, colours);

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
            for (auto* head : VehicleManager::VehicleList())
            {
                const bool isRoad = head->vehicleType == VehicleType::bus || head->vehicleType == VehicleType::truck || head->vehicleType == VehicleType::tram;
                if (followRoad ? !isRoad : head->vehicleType != VehicleType::train)
                {
                    continue;
                }
                Vehicles::Vehicle train(*head);
                const auto speed = train.veh2->currentSpeed.getRaw();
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
            if (_followed == EntityId::null)
            {
                Logging::error("LIGHTSHOT: no moving train in this save");
                _lightshotDone = true;
                return;
            }
            main->viewportZoomSet(0, false);
            Logging::info("LIGHTSHOT: following train {}", enumValue(_followed));
        }
        auto* head = EntityManager::get<Vehicles::VehicleHead>(_followed);
        if (head == nullptr)
        {
            _lightshotDone = true;
            return;
        }
        Vehicles::Vehicle train(*head);
        main->viewportCentreOnTile(train.cars.firstCar.front->position);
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

    void update()
    {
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
