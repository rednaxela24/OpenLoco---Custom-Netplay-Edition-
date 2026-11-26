#include "GameState.h"
#include "Graphics/Colour.h"
#include "Graphics/DrawingContext.h"
#include "Graphics/Gfx.h"
#include "Graphics/ImageIds.h"
#include "Graphics/RenderTarget.h"
#include "Graphics/TextRenderer.h"
#include "Localisation/FormatArguments.hpp"
#include "Localisation/StringIds.h"
#include "Objects/InterfaceSkinObject.h"
#include "Objects/VehicleObject.h"
#include "Objects/ObjectManager.h"
#include "Objects/ObjectUtils.h"
#include "Objects/RoadObject.h"
#include "Objects/RoadStationObject.h"
#include "Objects/TrainStationObject.h"
#include "Construction/Construction.h"
#include "Scenario/Scenario.h"
#include "Ui.h"
#include "Ui/Widget.h"
#include "Ui/Widgets/ButtonWidget.h"
#include "Ui/Widgets/CaptionWidget.h"
#include "Ui/Widgets/FrameWidget.h"
#include "Ui/Widgets/ImageButtonWidget.h"
#include "Ui/Widgets/PanelWidget.h"
#include "Ui/WindowManager.h"
#include "World/Company.h"
#include "World/CompanyManager.h"

#include <algorithm>
#include <array>
#include <vector>

// Logic behind the toolbar's station button. Players found the first version - a dropdown
// listing track and road TYPES - confusing: "I click on stops and get roads". They think in
// kinds of stop, so the button offers exactly those: train station, tram stop, bus stop, truck
// stop. Picking one opens the construction window on the station tab with that stop
// preselected, using the track or road type that was built last where that fits.
//
// v3.5 showed the kinds in a window of its own. v3.7 turned that into a normal toolbar
// dropdown (ToolbarTop.cpp), because the window did not open when sliding along the toolbar
// with a menu open, unlike every other button there.
namespace OpenLoco::Ui::Windows::StationPicker
{
    enum class Kind : uint8_t
    {
        rail,
        tram,
        bus,
        truck,
    };

    struct Choice
    {
        uint8_t trackOrRoad = 0xFF; // bit 7 set: road object
        uint8_t station = 0xFF;
    };

    static bool isRoadIndex(uint8_t objIndex)
    {
        return (objIndex & (1 << 7)) != 0;
    }

    // Station object of the wanted kind on this track/road type; prefers the one built last.
    static uint8_t pickStation(uint8_t objIndex, Kind kind)
    {
        if (!isRoadIndex(objIndex))
        {
            const auto stations = getAvailableCompatibleStations(objIndex, TransportMode::rail);
            if (stations.empty())
            {
                return 0xFF;
            }
            const auto last = Scenario::getConstruction().trainStations[objIndex];
            return std::find(stations.begin(), stations.end(), last) != stations.end() ? last : stations[0];
        }

        const auto stations = getAvailableCompatibleStations(objIndex, TransportMode::road);
        const auto fits = [kind](uint8_t station) {
            const auto* obj = ObjectManager::get<RoadStationObject>(station);
            if (kind == Kind::truck)
            {
                return obj->hasFlags(RoadStationFlags::freight);
            }
            return obj->hasFlags(RoadStationFlags::passenger);
        };

        const auto last = Scenario::getConstruction().roadStations[objIndex & 0x7F];
        if (last != 0xFF && std::find(stations.begin(), stations.end(), last) != stations.end() && fits(last))
        {
            return last;
        }
        for (auto station : stations)
        {
            if (fits(station))
            {
                return station;
            }
        }
        // A tram line whose stops are not flagged as passenger stops still deserves a button.
        if (kind == Kind::tram && !stations.empty())
        {
            return stations[0];
        }
        return 0xFF;
    }

    static bool roadMatchesKind(uint8_t objIndex, Kind kind)
    {
        if (!isRoadIndex(objIndex))
        {
            return kind == Kind::rail;
        }
        if (kind == Kind::rail)
        {
            return false;
        }
        const auto* road = ObjectManager::get<RoadObject>(objIndex & 0x7F);
        const bool isTram = !road->hasFlags(RoadObjectFlags::isRoad);
        return isTram == (kind == Kind::tram);
    }

    static Choice findChoice(Kind kind)
    {
        const auto company = CompanyManager::getControllingId();

        // Tram tracks may be listed with the railways (isRail flag), so look at both lists.
        std::vector<uint8_t> candidates;
        const auto preferred = kind == Kind::rail ? getGameState().lastRailroadOption : getGameState().lastRoadOption;
        for (auto objIndex : companyGetAvailableRailTracks(company))
        {
            candidates.push_back(objIndex);
        }
        for (auto objIndex : companyGetAvailableRoads(company))
        {
            candidates.push_back(objIndex);
        }
        // The type built last goes first.
        auto it = std::find(candidates.begin(), candidates.end(), preferred);
        if (it != candidates.end())
        {
            std::rotate(candidates.begin(), it, it + 1);
        }

        for (auto objIndex : candidates)
        {
            if (!roadMatchesKind(objIndex, kind))
            {
                continue;
            }
            const auto station = pickStation(objIndex, kind);
            if (station != 0xFF)
            {
                return Choice{ objIndex, station };
            }
        }
        return {};
    }

    bool isAvailable(size_t kindIndex)
    {
        return kindIndex < kNumKinds && findChoice(static_cast<Kind>(kindIndex)).station != 0xFF;
    }

    void build(size_t kindIndex)
    {
        if (kindIndex >= kNumKinds)
        {
            return;
        }
        const auto choice = findChoice(static_cast<Kind>(kindIndex));
        if (choice.station == 0xFF)
        {
            return;
        }

        // Same bookkeeping the station tab does when a stop is picked there, so the
        // construction window opens with this very stop selected.
        if (isRoadIndex(choice.trackOrRoad))
        {
            Scenario::getConstruction().roadStations[choice.trackOrRoad & 0x7F] = choice.station;
        }
        else
        {
            Scenario::getConstruction().trainStations[choice.trackOrRoad] = choice.station;
        }

        auto* window = Construction::openWithFlags(choice.trackOrRoad);
        if (window != nullptr && !window->isDisabled(Construction::Common::widx::tab_station))
        {
            Construction::Common::switchTab(*window, Construction::Common::widx::tab_station);
            Construction::getConstructionState().lastSelectedStationType = choice.station;
            window->invalidate();
        }
    }
}
