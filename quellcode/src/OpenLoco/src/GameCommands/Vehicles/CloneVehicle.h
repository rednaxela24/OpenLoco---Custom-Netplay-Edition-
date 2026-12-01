#pragma once

#include "GameCommands/GameCommands.h"

namespace OpenLoco::GameCommands
{
    struct VehicleCloneArgs
    {
        static constexpr auto command = GameCommand::vehicleClone;

        VehicleCloneArgs() = default;
        explicit VehicleCloneArgs(const registers& regs)
            : vehicleHeadId(static_cast<EntityId>(regs.ax))
            , withoutOrders(regs.edx == kWithoutOrdersMarker)
        {
        }

        EntityId vehicleHeadId;
        // Multiplayer edition (v4.11, network version 15): "clone without route" - a copy of
        // the vehicle with an empty order table. Players asked for it to set up a new line
        // with the same rolling stock. Marked in edx; anything else (older callers leave
        // kDefaultRegValue there) clones the orders as before.
        bool withoutOrders = false;
        static constexpr int32_t kWithoutOrdersMarker = 0x4E4F5244; // "NORD"

        explicit operator registers() const
        {
            registers regs;
            regs.ax = enumValue(vehicleHeadId);
            if (withoutOrders)
            {
                regs.edx = kWithoutOrdersMarker;
            }
            return regs;
        }
    };

    void cloneVehicle(registers& regs);
}
