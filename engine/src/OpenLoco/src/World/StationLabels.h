#pragma once

#include <cstdint>

namespace OpenLoco
{
    struct Station;
}

// 28.12.2026: which station names are shown on the map. Zoomed out, the name plates of a grown
// network covered whole towns. So from the first zoom step on, names no longer lie on top of each
// other (the more important station keeps its plate) and plain bus, tram and lorry stops only show
// theirs with the mouse over the stop. While something is being built or orders are given, all
// names are there: they are what the player clicks on. The same for a town whose list of stops is
// open (TownWindow.cpp). Setting stationNamesTidy, view menu: "All stops when zoomed out" is off.
// Purely visual, each player for themselves.
namespace OpenLoco::StationLabels
{
    // Works out the plates for this zoom level again if a station, its name or place has changed.
    // Not thread safe: call it before the view is painted.
    void update(uint8_t zoom);

    // Counts up whenever other names are shown than before: then the view has to be redrawn.
    uint32_t revision();

    // Includes the station under the mouse.
    bool isShown(const Station& station, uint8_t zoom);

    // The stop under the mouse in a town's list of stops: its plate is lit up like one under the mouse.
    bool isMarked(const Station& station);
}
