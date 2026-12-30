#include "PaintStation.h"
#include "Graphics/Colour.h"
#include "Graphics/RenderTarget.h"
#include "Map/StationElement.h"
#include "Map/TrackElement.h"
#include "Objects/CargoObject.h"
#include "Objects/ObjectManager.h"
#include "Objects/TrainStationObject.h"
#include "Paint.h"
#include "PaintAirport.h"
#include "PaintDocks.h"
#include "PaintRoadStation.h"
#include "PaintTrainStation.h"
#include "Ui.h"
#include "Ui/ViewportInteraction.h"
#include "World/CompanyManager.h"
#include "World/Station.h"
#include "World/StationManager.h"
#include <algorithm>
#include <sfl/static_vector.hpp>

namespace OpenLoco::Paint
{
    // 0x0042F550
    // The places of a station object alternate between the two platforms: in the views 0 and 1 the
    // even ones lie on the back platform, in 2 and 3 the odd ones (flag 0: even places, flag 1: odd
    // places). Every place but the very first used to count as odd, so nearly everyone waiting on the
    // back platform was painted with the front one: on top of the train standing between them.
    // Paint order only.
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

                const auto offset = isPeople ? cargoOffsets[i][1] : cargoOffsets[i][0];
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
