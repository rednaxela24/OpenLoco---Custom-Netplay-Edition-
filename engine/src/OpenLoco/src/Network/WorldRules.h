#pragma once

#include <cstdint>

namespace OpenLoco::Network
{
    // v5.0: settings that change what the world does, not only how it looks. Every instance used
    // to take its own copy from its own openloco.yml. Two players with a different tick in the
    // options calculated two different worlds, and a resync did not help: the next train at a
    // signal parted them again.
    //
    // In a network game the host's values count, frozen when the server opens. The client gets
    // them with the world (RequestStateResponse) and leaves its own settings alone.
    enum class WorldRule : uint8_t
    {
        breakdownsDisabled,
        companyAIDisabled,
        vehicleLoadPenaltyDisabled,
        townGrowthDisabled,
        trainsReverseAtSignals,
        stationSizeLimitDisabled,
        keepCargoModifyPickup,
        buildLockedVehicles,
    };

    // For code that belongs to the simulation or to a game command. Ask this, never Config::get().
    bool isWorldRule(WorldRule rule);

    // Host: the current settings count from now on until the game is closed. Meanwhile the options
    // and the cheat window show these values and are greyed out.
    void freezeWorldRules();
    // Client: the host's rules, 0 when the host is older than v5.0 and did not send any.
    void adoptWorldRules(uint32_t packed);
    void releaseWorldRules();
    bool areWorldRulesFrozen();

    // For the packet: one bit per rule, plus the highest bit as "these are rules".
    uint32_t packedWorldRules();
}
