#include "Headquarters.h"
#include "Economy/Economy.h"
#include "Economy/Expenditures.h"
#include "Map/BuildingElement.h"
#include "Map/TileManager.h"
#include "World/Company.h"
#include "World/CompanyManager.h"
#include "World/Town.h"
#include "World/TownManager.h"
#include <algorithm>
#include <array>

namespace OpenLoco::Headquarters
{
    // Performance index (0..1000, shown as 0..100 %) from which a look is earned. The original
    // handed out a new look every 200 points; this is stricter on purpose, the top level is
    // meant to be the reward of a long, profitable game.
    static constexpr std::array<int16_t, 4> kLevelThresholds = { 250, 450, 650, 850 };

    static constexpr uint8_t kPercentPerLevel = 3;
    static constexpr uint8_t kRatingPerLevel = 10;
    static constexpr uint8_t kFasterGrowthFromLevel = 4;
    static constexpr uint8_t kMaxBuildSpeed = 4;

    currency32_t basePrice()
    {
        // Cost index 1 starts at 1024 in 1900 and grows by 20/4096 a month (Economy.cpp), so
        // 3 x factor is about 3 000 in 1900, 24 000 in 1936 and 55 000 in 1950.
        return Economy::getInflationAdjustedCost(3, 1, 0);
    }

    currency32_t monthlyUpkeep(uint8_t level)
    {
        if (level < 3)
        {
            return 0;
        }
        return static_cast<currency32_t>(static_cast<int64_t>(basePrice()) * 2 * (level - 2) / 100);
    }

    uint8_t earnedVariation(int16_t performanceIndex)
    {
        uint8_t variation = 0;
        for (const auto threshold : kLevelThresholds)
        {
            if (performanceIndex >= threshold)
            {
                variation++;
            }
        }
        return variation;
    }

    std::optional<uint8_t> currentVariation(const Company& company)
    {
        if (company.headquartersX == -1)
        {
            return std::nullopt;
        }
        const auto pos = World::toTileSpace(World::Pos2(company.headquartersX, company.headquartersY));
        for (auto& el : World::TileManager::get(pos))
        {
            auto* elBuilding = el.as<World::BuildingElement>();
            if (elBuilding == nullptr || elBuilding->isGhost() || elBuilding->baseZ() != company.headquartersZ)
            {
                continue;
            }
            return elBuilding->variation();
        }
        return std::nullopt;
    }

    uint8_t nextVariation(const Company& company)
    {
        const auto earned = earnedVariation(company.performanceIndex);
        const auto current = currentVariation(company).value_or(0);
        if (earned > current)
        {
            return current + 1;
        }
        if (earned < current)
        {
            return current - 1;
        }
        return current;
    }

    std::optional<Benefits> getBenefits(CompanyId companyId)
    {
        if (companyId == CompanyId::null || companyId == CompanyId::neutral || !CompanyManager::isPlayerCompany(companyId))
        {
            return std::nullopt;
        }
        const auto* company = CompanyManager::get(companyId);
        if (company == nullptr)
        {
            return std::nullopt;
        }
        const auto variation = currentVariation(*company);
        if (!variation)
        {
            return std::nullopt;
        }
        // The headquarters covers 2x2 tiles; its middle decides which town it belongs to.
        const auto centre = World::Pos2(company->headquartersX + World::kTileSize, company->headquartersY + World::kTileSize);
        const auto town = TownManager::getClosestTownAndDensity(centre);
        if (!town)
        {
            return std::nullopt;
        }

        const auto level = static_cast<uint8_t>(std::min<int>(*variation + 1, kMaxLevel));
        Benefits benefits{};
        benefits.level = level;
        benefits.town = town->first;
        benefits.constructionDiscountPercent = static_cast<uint8_t>(kPercentPerLevel * level);
        benefits.cargoBonusPercent = static_cast<uint8_t>(kPercentPerLevel * level);
        benefits.ratingPerMonth = static_cast<uint8_t>(kRatingPerLevel * level);
        benefits.fasterGrowth = level >= kFasterGrowthFromLevel;
        if (*variation < kLevelThresholds.size())
        {
            benefits.nextLevelPerformance = kLevelThresholds[*variation];
        }
        benefits.upkeepPerMonth = monthlyUpkeep(level);
        return benefits;
    }

    currency32_t adjustConstructionCost(CompanyId companyId, currency32_t cost, const World::Pos3& position)
    {
        if (cost <= 0 || !World::validCoords(World::Pos2(position.x, position.y)))
        {
            return cost;
        }
        const auto benefits = getBenefits(companyId);
        if (!benefits)
        {
            return cost;
        }
        // "In the town" the way the game itself judges it: closest town, and close enough to
        // count as built up (density 0 is open country between towns).
        const auto town = TownManager::getClosestTownAndDensity(World::Pos2(position.x, position.y));
        if (!town || town->first != benefits->town || town->second == 0)
        {
            return cost;
        }
        return static_cast<currency32_t>(static_cast<int64_t>(cost) * (100 - benefits->constructionDiscountPercent) / 100);
    }

    currency32_t adjustCargoPayment(CompanyId companyId, TownId stationTown, currency32_t payment)
    {
        if (payment <= 0)
        {
            return payment;
        }
        const auto benefits = getBenefits(companyId);
        if (!benefits || benefits->town != stationTown)
        {
            return payment;
        }
        return static_cast<currency32_t>(static_cast<int64_t>(payment) * (100 + benefits->cargoBonusPercent) / 100);
    }

    void chargeMonthlyUpkeep(CompanyId companyId)
    {
        const auto benefits = getBenefits(companyId);
        if (!benefits || benefits->upkeepPerMonth <= 0)
        {
            return;
        }
        CompanyManager::applyPaymentToCompany(companyId, benefits->upkeepPerMonth, ExpenditureType::Miscellaneous);
    }

    void applyMonthlyTownBonus(Town& town)
    {
        for (const auto& company : CompanyManager::companies())
        {
            const auto benefits = getBenefits(company.id());
            if (!benefits || benefits->town != town.id())
            {
                continue;
            }
            town.adjustCompanyRating(company.id(), benefits->ratingPerMonth);
            if (benefits->fasterGrowth)
            {
                town.buildSpeed = static_cast<uint8_t>(std::min<int>(town.buildSpeed + 1, kMaxBuildSpeed));
            }
        }
    }
}
