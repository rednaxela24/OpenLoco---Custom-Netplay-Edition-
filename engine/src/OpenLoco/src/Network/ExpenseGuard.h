#pragma once

#include <cstdint>

// Both players share one company and with it one bank account. Before this player sends a
// command that costs a lot - or that pushes their spending this game month past a limit -
// they are asked once. Local only: the question is answered before anything goes over the
// network, so the other machine never sees a command that was declined.
namespace OpenLoco::Network::ExpenseGuard
{
    // queryResult is what the local query pass of the command returned (its cost, or
    // GameCommands::kFailure). Returns false if the player declined; the command must then
    // not be sent.
    bool confirm(uint32_t command, uint32_t queryResult);
    // v4.12: this player's own command has run (replicated, on this machine). Only now does
    // its cost count towards the month - a command that fails on execution costs nothing.
    void recordExecuted(uint32_t command, uint32_t result);
}
