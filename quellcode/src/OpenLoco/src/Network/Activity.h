#pragma once

#include "Localisation/StringIds.h"
#include <cstdint>
#include <deque>
#include <string>

// Multiplayer edition: who did what with the shared company.
//
// Both players run company 0, so the game itself cannot tell their spending apart. Every
// replicated command carries its sender since network version 7, and both machines execute
// the same command list, so each of them can keep these numbers on its own - nothing here is
// game state, nothing is sent, and a rejoin simply starts counting again.
namespace OpenLoco::Network::Activity
{
    struct Totals
    {
        int64_t construction{};    // costs of everything that is neither a vehicle nor the loan
        int64_t refunds{};         // money back from demolition (stored positive)
        int64_t vehiclesBought{};  // vehicle purchases and copies
        int64_t vehiclesSold{};    // sale proceeds (stored positive)
        uint32_t vehiclesBoughtCount{};
        uint32_t vehiclesSoldCount{};
        uint32_t actions{};        // successful commands of any kind
    };

    struct Line
    {
        bool own{};
        std::string text;
        uint32_t timeMs{};
        bool isLoan{};
    };

    void reset();

    // Called by client and server after each replicated command. 'own' is true when this
    // machine's player issued it. loanBefore/loanAfter are the company's loan around it.
    void onCommandExecuted(uint32_t command, bool own, uint32_t result, int64_t loanBefore, int64_t loanAfter);

    // Folds bursts (eight carriages bought in one go) into one line and pops up the ticker.
    void update();

    const Totals& getTotals(bool own);
    const std::deque<Line>& getRecentLines();
}
