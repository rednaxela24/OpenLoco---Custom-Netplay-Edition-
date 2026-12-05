#pragma once

#include "GameCommands/GameCommands.h"
#include "Types.hpp"
#include <cstdint>
#include <string>
#include <string_view>

namespace OpenLoco::Network
{
    // One replicated game command as both the host (NetworkServer::runGameCommands) and the
    // client (NetworkClient::runGameCommandsForTick) execute it. Until v4.12 both carried their
    // own copy of this block, and every fix had to be made twice - and once was not
    // (vehicleOrdersCopy/vehicleReplace in the order reshuffle list came to the client later).
    struct ReplicatedCommand
    {
        uint32_t index{};
        uint32_t tick{};
        CompanyId company{};
        GameCommands::registers regs{};
        // Given by this machine's player. Only those may open an error window and count
        // towards this player's balance and expense notice; the other player saw their error
        // on their own screen already.
        bool ownCommand{};
        std::string_view role; // "server" or "client", for the CMD-EXEC line
        std::string by;        // who gave it, for the CMD-EXEC line
    };

    // Runs the command exactly as every instance must and returns its result: clears this
    // machine's construction and vehicle previews first, executes it, drops stale order labels,
    // writes the CMD-EXEC line (its format is read by selbsttest.ps1 - keep it) and updates the
    // local activity and expense bookkeeping.
    uint32_t executeReplicatedCommand(const ReplicatedCommand& command);

    // "123" or "FAILED(err=<string id>)" - as in CMD-EXEC and CMD-MISMATCH.
    std::string describeCommandResult(uint32_t result);
}
