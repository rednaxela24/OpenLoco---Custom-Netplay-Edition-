#pragma once

#include "GameCommands/GameCommands.h"

namespace OpenLoco::GameCommands
{
    // Multiplayer edition: replaces the whole order table of `head` with a copy of the order
    // table of `source`. Both vehicles must be of the same kind (bus to bus, ship to ship).
    // One command, so both machines copy the identical table at the identical tick.
    // v4.9 (network version 13): source EntityId::null clears the route (route manager,
    // Ui/Windows/RouteManager.cpp) - one command instead of one vehicleOrderDelete per order.
    struct VehicleOrdersCopyArgs
    {
        static constexpr auto command = GameCommand::vehicleOrdersCopy;

        VehicleOrdersCopyArgs() = default;
        explicit VehicleOrdersCopyArgs(const registers& regs)
            : head(EntityId(regs.di))
            , source(EntityId(regs.ax))
        {
        }

        EntityId head;
        EntityId source;

        explicit operator registers() const
        {
            registers regs;
            regs.di = enumValue(head);
            regs.ax = enumValue(source);
            return regs;
        }
    };

    void vehicleOrdersCopy(registers& regs);

    // Shared with VehicleReplace: the checks and the copy itself, without the command wrapper.
    uint32_t copyVehicleOrders(EntityId headId, EntityId sourceId, uint8_t flags);
}
