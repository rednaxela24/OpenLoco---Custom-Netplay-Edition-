#pragma once
#include "Graphics/LitWindows.h"
#include "Types.hpp"
#include <optional>

namespace OpenLoco::Vehicles
{
    struct VehicleBase;
    struct VehicleBody;
}

namespace OpenLoco::Paint
{
    struct PaintSession;
    void paintVehicleEntity(PaintSession& session, Vehicles::VehicleBase* base);
    // The light in the windows of a coach, bus or tram at night; none for engines and goods wagons.
    std::optional<LitWindows::Tone> litWindowsOf(const Vehicles::VehicleBody& body);
}
