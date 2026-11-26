#pragma once

#include "Engine/Limits.h"
#include "Town.h"
#include <OpenLoco/Core/LocoFixedVector.hpp>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace OpenLoco::TownManager
{
    Town* initialiseTown(World::Pos2 pos);
    void reset();
    FixedVector<Town, Limits::kMaxTowns> towns();
    Town* get(TownId id);
    std::optional<std::pair<TownId, uint8_t>> getClosestTownAndDensity(const World::Pos2& loc);
    void update();
    void updateLabels();
    // Renames the towns with the given (Loco-encoded) names; see TownManager.cpp.
    size_t renameTownsFromList(const std::vector<std::string>& names);
    void updateMonthly();
    Town* updateTownInfo(const World::Pos2& loc, uint32_t population, uint32_t populationCapacity, int16_t rating, int16_t numBuildings);
    void resetBuildingsInfluence();
}
