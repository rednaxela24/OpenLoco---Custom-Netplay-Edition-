#include "PaintStation.h"
#include "Graphics/Colour.h"
#include "Graphics/RenderTarget.h"
#include "Map/StationElement.h"
#include "Map/TrackElement.h"
#include "Objects/AirportObject.h"
#include "Objects/CargoObject.h"
#include "Objects/ObjectManager.h"
#include "Objects/TrainStationObject.h"
#include "Paint.h"
#include "Graphics/Lights.h"
#include "PaintAirport.h"
#include "PaintDocks.h"
#include "PaintRoadStation.h"
#include "PaintTrainStation.h"
#include "Ui.h"
#include "Ui/ViewportInteraction.h"
#include "World/CompanyManager.h"
#include "World/Station.h"
#include "World/StationManager.h"
#include <OpenLoco/Math/Vector.hpp>

namespace OpenLoco::Paint
{
    // 0x0042F550
    // Netplay Edition: the places of a station object alternate between the two platforms, in the views 0 and 1
    // the even ones lie on the back platform, in 2 and 3 the odd ones (flag 0: even places, flag 1: odd places).
    // Every place but the very first used to count as odd, so nearly everyone waiting on the back platform was
    // painted with the front one: on top of the train standing between them. Paint order only.
    void paintStationCargo(PaintSession& session, const World::StationElement& elStation, const uint8_t flags, const uint32_t cargoTypes, std::span<const std::array<World::Pos3, 2>> cargoOffsets, const int16_t offsetZ, const World::Pos3& boundBoxOffset, const World::Pos3& boundBoxSize)
    {
        if (elStation.isGhost())
        {
            return;
        }
        if (session.getRenderTarget()->zoomLevel > 0)
        {
            return;
        }

        const auto* station = StationManager::get(elStation.stationId());
        const auto unkPosHash = (session.getUnkPosition().x + session.getUnkPosition().y) / 32;

        struct Waiting
        {
            ImageId image;
            World::Pos3 offset;
        };
        sfl::static_vector<Waiting, 128> waiting;

        uint8_t cargoId = 0;
        for (auto& cargoStat : station->cargoStats)
        {
            const auto* cargoObj = ObjectManager::get<CargoObject>(cargoId);
            if (!(cargoTypes & (1 << cargoId)))
            {
                cargoId++;
                continue;
            }
            cargoId++;
            if (cargoStat.densityPerTile == 0)
            {
                continue;
            }

            if (cargoObj->numPlatformVariations == 0)
            {
                continue;
            }

            const bool isPeople = cargoObj->hasFlags(CargoObjectFlags::unk0);
            if (!(flags & (isPeople ? (1 << 2) : (1 << 3))))
            {
                continue;
            }

            uint32_t variation = cargoObj->numPlatformVariations - 1;
            variation &= unkPosHash;
            for (uint32_t i = 0; i < cargoStat.densityPerTile; ++i)
            {
                if (variation >= cargoObj->numPlatformVariations)
                {
                    variation = 0;
                }
                const auto curVariation = variation;
                variation++;

                // TODO: Investigate if updateCargoDistribution should cap to prevent this ever being hit
                if (i >= cargoOffsets.size() || waiting.size() == waiting.max_size())
                {
                    break;
                }
                if (!(flags & ((i & 1) ? (1 << 1) : (1 << 0))))
                {
                    continue;
                }

                const auto& goodsPlace = cargoOffsets[i][0];
                auto offset = isPeople ? cargoOffsets[i][1] : goodsPlace;
                if (isPeople && session.getRenderTarget()->hd)
                {
                    // The sharp platforms show a clear edge and the people stood right on it: step back. A little
                    // more on the front platform, where the figure itself covers the edge and the track behind.
                    // At kerbs people and goods share one row, there everyone stays where he is.
                    const bool alongX = boundBoxSize.x > boundBoxSize.y;
                    auto& across = alongX ? offset.y : offset.x;
                    if (across != (alongX ? goodsPlace.y : goodsPlace.x))
                    {
                        across += across < World::kTileSize / 2 ? -2 : 3;
                    }
                }
                const auto imageId = ImageId{ cargoObj->unitInlineSprite + Cargo::ImageIds::kStationPlatformBegin + curVariation };
                waiting.push_back({ imageId, offset + World::Pos3{ 0, 0, offsetZ } });
            }
        }

        // Far to near (the offsets are in view coordinates), so that nobody covers someone standing in front.
        std::stable_sort(waiting.begin(), waiting.end(), [](const Waiting& a, const Waiting& b) { return a.offset.x + a.offset.y < b.offset.x + b.offset.y; });
        for (const auto& item : waiting)
        {
            session.addToPlotListAsChild(item.image, item.offset, boundBoxOffset, boundBoxSize);
        }
    }

    // Multiplayer edition: the lamps along the runway, green where aircraft touch down and red at
    // the far end. The original picture of the large airport shows them as tiny posts every 8 units,
    // 30 units from the middle of the runway; every second one shines. Nothing else on an airport
    // gets a lamp here - the terminal has its lit windows, the aircraft their own lights.
    // The runway of all three original airports lies along x and is as long as the airport.
    static void addRunwayLights(PaintSession& session, const World::StationElement& elStation)
    {
        constexpr int kLampSide = 30;
        constexpr int kLampSpacing = 16;
        constexpr int kLampFirst = 4;
        constexpr std::array<int, 4> kEndLamps = { -18, -6, 6, 18 };

        const auto* airportObj = ObjectManager::get<AirportObject>(elStation.objectId());
        const auto* station = StationManager::get(elStation.stationId());
        if (airportObj == nullptr || station == nullptr)
        {
            return;
        }
        const auto nodes = airportObj->getMovementNodes();
        const auto touchdown = std::find_if(nodes.begin(), nodes.end(), [](const auto& node) { return node.hasFlags(AirportMovementNodeFlags::touchdown); });
        if (touchdown == nodes.end())
        {
            return; // heliport
        }
        const auto tile = session.getUnkPosition();
        const auto rotate = [&](const World::Pos2& pos, uint8_t rotation) { return Math::Vector::rotate(pos - World::Pos2(16, 16), rotation) + World::Pos2(16, 16); };
        // This tile in the airport's own coordinates.
        const auto local = rotate(World::Pos2(tile.x, tile.y) - World::Pos2(station->airportStartPos) + World::Pos2(16, 16), (4 - station->airportRotation) & 3) - World::Pos2(16, 16);
        const int side = local.y + 16 < touchdown->y ? -1 : 1;
        if (local.y != touchdown->y + (side < 0 ? -32 : 0))
        {
            return; // not a runway tile
        }
        const auto add = [&](int x, int y, Lights::Kind kind) {
            const auto world = rotate(World::Pos2(x, y), station->airportRotation) + World::Pos2(station->airportStartPos);
            Lights::addAtWorld(World::Pos3(world.x, world.y, elStation.baseHeight() + 1), session.getRotation(), kind, 0, { .groundZ = elStation.baseHeight() });
        };
        for (int x = local.x + kLampFirst; x < local.x + 32; x += kLampSpacing)
        {
            add(x, touchdown->y + side * kLampSide, Lights::Kind::runwayEdge);
        }
        const int start = airportObj->maxX * 32;
        const int end = airportObj->minX * 32;
        if (local.x != start && local.x != end)
        {
            return;
        }
        for (const auto lamp : kEndLamps)
        {
            if ((lamp < 0) == (side < 0))
            {
                add(local.x == start ? start + 30 : end + 2, touchdown->y + lamp, local.x == start ? Lights::Kind::runwayStart : Lights::Kind::runwayEnd);
            }
        }
    }

    // Three lamps per dock where the quay is open: beside the office, behind the shed and under the
    // roof at the water. One lamp in the middle of each tile stood on the roofs.
    static void addDockLights(PaintSession& session, const World::StationElement& elStation)
    {
        constexpr std::array<World::Pos3, 3> kLamps = { World::Pos3{ 24, -30, 19 }, World::Pos3{ -26, 30, 19 }, World::Pos3{ 16, 3, 22 } };
        constexpr std::array<World::Pos2, 4> kTiles = { World::Pos2{ 0, 0 }, World::Pos2{ 0, 32 }, World::Pos2{ 32, 32 }, World::Pos2{ 32, 0 } };

        const auto corner = kTiles[elStation.sequenceIndex()] - World::Pos2(32, 32); // of this tile, seen from the middle of the dock
        const auto tile = session.getUnkPosition();
        const auto view = (session.getRotation() + elStation.rotation()) & 3;
        for (const auto& lamp : kLamps)
        {
            // Light is laid over the finished picture: a lamp behind the shed would shine on its roof.
            const std::array<int, 4> towardsViewer = { lamp.x + lamp.y, lamp.y - lamp.x, -lamp.x - lamp.y, lamp.x - lamp.y };
            if (towardsViewer[view] < -10)
            {
                continue;
            }
            const auto pos = Math::Vector::rotate(World::Pos2(lamp.x, lamp.y), elStation.rotation()) - corner;
            if (pos.x >= 0 && pos.x < 32 && pos.y >= 0 && pos.y < 32)
            {
                Lights::addAtWorld(World::Pos3(tile.x + pos.x, tile.y + pos.y, elStation.baseHeight() + lamp.z), session.getRotation(), Lights::Kind::dock, 0, { .groundZ = elStation.baseHeight() });
            }
        }
    }

    // 0x0048B313
    void paintStation(PaintSession& session, const World::StationElement& elStation)
    {
        if (elStation.isAiAllocated() && !showAiPlanningGhosts())
        {
            return;
        }

        if (elStation.isGhost()
            && CompanyManager::getSecondaryPlayerId() != CompanyId::null
            && CompanyManager::getSecondaryPlayerId() == elStation.owner())
        {
            return;
        }

        // Multiplayer edition: stations shine at night (Graphics/Lights.h).
        if (Lights::isCapturing() && !elStation.isGhost())
        {
            const auto tile = session.getUnkPosition(); // the tile being painted (getSpritePosition is only set for entities)
            const auto centre = World::Pos3(tile.x + 16, tile.y + 16, elStation.baseHeight());
            switch (elStation.stationType())
            {
                case StationType::trainStation:
                case StationType::roadStation:
                    Lights::addAtWorld(centre + World::Pos3(0, 0, 20), session.getRotation(), Lights::Kind::platform, 0, { .groundZ = elStation.baseHeight() });
                    break;
                case StationType::airport:
                    addRunwayLights(session, elStation);
                    break;
                case StationType::docks:
                    addDockLights(session, elStation);
                    break;
            }
        }

        switch (elStation.stationType())
        {
            case StationType::trainStation:
                paintTrainStation(session, elStation);
                break;
            case StationType::roadStation:
                paintRoadStation(session, elStation);
                break;
            case StationType::airport:
                paintAirport(session, elStation);
                break;
            case StationType::docks:
                paintDocks(session, elStation);
                break;
        }
    }
}
