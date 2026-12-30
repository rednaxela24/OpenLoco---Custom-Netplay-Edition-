#pragma once

#include "Types.hpp"
#include <cstdint>
#include <vector>

namespace OpenLoco::Vehicles
{
    struct VehicleHead;
}

// Which vehicles run on the same line (28.12.2026). The game itself has no lines, only the orders of
// every vehicle; here a line is all vehicles of a kind that go to the same stops in the same order.
// Purely for display: the number on the front of buses and trams and the list in the route manager.
namespace OpenLoco::Vehicles::LineNumbers
{
    // The same for all vehicles of a line, empty if this one has no stops. A - B - C is the same line
    // as B - C - A.
    std::vector<uint16_t> keyOf(const VehicleHead& head);

    // Numbers the lines of buses and trams anew, at most once a second. Not while the world is painted.
    // Returns true if a number changed.
    bool update();

    // 0 if the vehicle runs on no line. A line has the number of its first vehicle ("Bus 14" runs on line 14).
    // So it stays the same when other lines come and go, and both players see the same one.
    uint16_t of(EntityId head);
}
