#pragma once

#include "GameCommands/GameCommands.h"

namespace OpenLoco::GameCommands
{
    // Multiplayer edition: "replace with" - buys a vehicle of object `objectId`, gives it the
    // old vehicle's orders, colours and express/local mode, sells the old one and, for road
    // vehicles, puts the new one exactly where the old one stood. Road, water and air only:
    // a train is many cars and keeps its orders anyway when cars are swapped.
    struct VehicleReplaceArgs
    {
        static constexpr auto command = GameCommand::vehicleReplace;

        VehicleReplaceArgs() = default;
        explicit VehicleReplaceArgs(const registers& regs)
            : head(EntityId(regs.di))
            , objectId(regs.dx)
        {
        }

        EntityId head;
        uint16_t objectId;

        explicit operator registers() const
        {
            registers regs;
            regs.di = enumValue(head);
            regs.edx = objectId;
            return regs;
        }
    };

    void vehicleReplace(registers& regs);
}
