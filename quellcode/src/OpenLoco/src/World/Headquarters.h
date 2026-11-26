#pragma once

#include "Economy/Currency.h"
#include "Types.hpp"
#include <OpenLoco/Engine/World.hpp>
#include <cstdint>
#include <optional>

namespace OpenLoco
{
    struct Company;
    struct Town;
}

// Multiplayer edition: the company headquarters as more than decoration.
//
// In the original the headquarters only changes its look with the company's performance. Here
// it pays off in the one town it stands in, and the better the company does, the more: lower
// construction costs there, more for cargo delivered to that town's stations, a town that
// warms to the company, and from level 4 a town that grows faster. To keep it from being a
// free lunch the building costs a hundred times the original price (about 25 000 in 1936 money;
// four times, as in v4.0, came to about 1 000 and the players called it far too cheap) and climbs
// at most one level a month.
//
// Everything here is computed from shared game state only (the headquarters building element,
// the company's performance, the town list), so both machines arrive at the same numbers
// without anything being sent. Only player companies benefit; the AI plays as in the original.
namespace OpenLoco::Headquarters
{
    constexpr uint8_t kMaxLevel = 5;
    constexpr int32_t kBuildCostFactor = 100;

    struct Benefits
    {
        uint8_t level;                       // 1..kMaxLevel, the building's look plus one
        TownId town;                         // the closest town, where all of it applies
        uint8_t constructionDiscountPercent; // on construction inside that town
        uint8_t cargoBonusPercent;           // on cargo delivered to that town's stations
        uint8_t ratingPerMonth;              // added to the company's rating with that town
        bool fasterGrowth;                   // town build speed one step higher
        std::optional<int16_t> nextLevelPerformance; // performance index needed for the next level
    };

    // The look (building variation 0..4) a company's performance earns.
    uint8_t earnedVariation(int16_t performanceIndex);

    // The look the headquarters has right now, read from the building itself.
    std::optional<uint8_t> currentVariation(const Company& company);

    // Monthly: one step towards the earned look, never more.
    uint8_t nextVariation(const Company& company);

    std::optional<Benefits> getBenefits(CompanyId companyId);

    // Called with the cost of a top level game command right before it is funding checked and
    // charged. Only positive construction costs inside the headquarters town change.
    currency32_t adjustConstructionCost(CompanyId companyId, currency32_t cost, const World::Pos3& position);

    currency32_t adjustCargoPayment(CompanyId companyId, TownId stationTown, currency32_t payment);

    // From Town::updateMonthly.
    void applyMonthlyTownBonus(Town& town);
}
